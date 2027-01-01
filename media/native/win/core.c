// Clock, errors, enumeration, process statistics, pointer state and the credential store.
#include "host.h"
#include "cpu.h"
#include <combaseapi.h>
#include <dwmapi.h>
#include <psapi.h>
#include <stdarg.h>
#include <timeapi.h>
#include <wincred.h>

// The engine, writer and uplink each hold a worker for the whole run, so the pool needs more slots than small CPUs have.
__attribute__((constructor)) static void pool_floor(void) { if (!getenv("BLOOD_THREADS")) _putenv_s("BLOOD_THREADS", "8"); }

// Whatever else lies in the folder of the download must not become part of the program. tools/ci/harden.py does the same
// for the DLLs that Windows loads before this runs.
__attribute__((constructor)) static void trust_system32(void) {
    SetDllDirectoryW(L""); // not the current folder
    PROCESS_MITIGATION_IMAGE_LOAD_POLICY p = { 0 };
    p.NoRemoteImages = 1; p.NoLowMandatoryLabelImages = 1; p.PreferSystem32Images = 1;
    SetProcessMitigationPolicy(ProcessImageLoadPolicy, &p, sizeof p); // no harm done where Windows refuses
}

void com_ready(void) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT; BOOL pending;
    if (InitOnceBeginInitialize(&once, 0, &pending, NULL) && pending) { CO_MTA_USAGE_COOKIE c; CoIncrementMTAUsage(&c); InitOnceComplete(&once, 0, NULL); }
}

static char g_err[512];
static SRWLOCK g_err_lock = SRWLOCK_INIT;

int32_t fail(int32_t code, const char *fmt, ...) {
    AcquireSRWLockExclusive(&g_err_lock);
    va_list ap; va_start(ap, fmt); vsnprintf(g_err, sizeof g_err, fmt, ap); va_end(ap);
    ReleaseSRWLockExclusive(&g_err_lock);
    return code < 0 ? code : -1;
}
int32_t fail_hr(const char *what, HRESULT hr) { return fail(-1, "%s failed (0x%08lX)", what, (unsigned long)hr); }

size_t copy_out(const char *s, size_t n, uint8_t *out, size_t cap) {
    if (out && cap) memcpy(out, s, n < cap ? n : cap);
    return n;
}
size_t bobs_error(uint8_t *out, size_t cap) {
    AcquireSRWLockShared(&g_err_lock);
    size_t n = copy_out(g_err, strlen(g_err), out, cap);
    ReleaseSRWLockShared(&g_err_lock);
    return n;
}

WCHAR *wide(const uint8_t *s, size_t n) {
    int k = n ? MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, NULL, 0) : 0;
    WCHAR *w = calloc((size_t)k + 1, sizeof *w);
    if (w && k) MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, w, k);
    return w;
}
size_t put_utf8(const WCHAR *w, char *out, size_t cap) {
    int k = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, (int)cap, NULL, NULL);
    if (k <= 0) { if (cap) out[cap - 1] = 0; k = (int)strlen(out) + 1; }
    for (int i = 0; i < k; i++) if (out[i] == '\t' || out[i] == '\n' || out[i] == '\r') out[i] = ' ';
    return (size_t)k - 1;
}
void text_add(Text *t, const char *fmt, ...) {
    char b[2048]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    if (n <= 0) return;
    if ((size_t)n >= sizeof b) n = sizeof b - 1;
    if (t->n + (size_t)n + 1 > t->cap) {
        size_t c = (t->cap ? t->cap * 2 : 4096) + (size_t)n; char *p = realloc(t->p, c);
        if (!p) return;
        t->p = p; t->cap = c;
    }
    memcpy(t->p + t->n, b, (size_t)n + 1); t->n += (size_t)n;
}
void text_addw(Text *t, const WCHAR *w) { char b[1024]; b[0] = 0; put_utf8(w, b, sizeof b); text_add(t, "%s", b); }

static int64_t g_freq;
int64_t bobs_now(void) {
    LARGE_INTEGER c;
    if (!g_freq) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_freq = f.QuadPart; }
    QueryPerformanceCounter(&c);
    return (c.QuadPart / g_freq) * 1000000000LL + (c.QuadPart % g_freq) * 1000000000LL / g_freq;
}
int64_t hns_now(void) { return bobs_now() / 100; }

void bobs_wait_until(int64_t ns) {
    static _Thread_local HANDLE timer;
    static _Thread_local bool precise;
    if (!timer) {
        timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
        precise = timer != NULL;
        if (!timer) { timeBeginPeriod(1); timer = CreateWaitableTimerW(NULL, FALSE, NULL); }
    }
    int64_t left = ns - bobs_now(), slack = precise ? 300000 : 1500000;
    if (left > slack && timer) {
        LARGE_INTEGER due; due.QuadPart = -((left - slack) / 100);
        if (SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, (DWORD)(left / 1000000 + 20));
    }
    while (bobs_now() < ns) YieldProcessor();
}

static BOOL CALLBACK on_monitor(HMONITOR m, HDC dc, LPRECT r, LPARAM lp) {
    (void)dc; (void)r;
    MONITORINFOEXW mi; mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(m, (MONITORINFO *)&mi)) return TRUE;
    Text *t = (Text *)lp;
    DISPLAY_DEVICEW dd = { sizeof dd };
    text_addw(t, mi.szDevice); text_add(t, "\t");
    if (EnumDisplayDevicesW(mi.szDevice, 0, &dd, 0) && dd.DeviceString[0]) text_addw(t, dd.DeviceString); else text_add(t, "Display");
    RECT b = mi.rcMonitor;
    text_add(t, "\t%ld\t%ld\t%ld\t%ld\t%d\n", b.left, b.top, b.right - b.left, b.bottom - b.top, (mi.dwFlags & MONITORINFOF_PRIMARY) ? 1 : 0);
    return TRUE;
}

static BOOL CALLBACK on_window(HWND w, LPARAM lp) {
    if (!IsWindowVisible(w) || IsIconic(w)) return TRUE;
    if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
    DWORD cloaked = 0; DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
    if (cloaked) return TRUE;
    WCHAR title[512]; if (!GetWindowTextW(w, title, 512) || !title[0]) return TRUE;
    RECT r; if (!GetClientRect(w, &r) || r.right < 32 || r.bottom < 32) return TRUE;
    WCHAR exe[MAX_PATH] = L""; DWORD pid = 0, n = MAX_PATH; GetWindowThreadProcessId(w, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p) { QueryFullProcessImageNameW(p, 0, exe, &n); CloseHandle(p); }
    const WCHAR *base = wcsrchr(exe, L'\\'); base = base ? base + 1 : exe;
    RECT o; GetWindowRect(w, &o); Text *t = (Text *)lp;
    text_add(t, "%llu\t", (unsigned long long)(uintptr_t)w); text_addw(t, title);
    text_add(t, "\t%ld\t%ld\t%ld\t%ld\t", o.left, o.top, r.right, r.bottom); text_addw(t, base); text_add(t, "\n");
    return TRUE;
}

static int CALLBACK on_font(const LOGFONTW *f, const TEXTMETRICW *m, DWORD kind, LPARAM lp) {
    (void)m; (void)kind; Text *t = (Text *)lp; char name[LF_FACESIZE * 4], row[LF_FACESIZE * 4 + 2];
    if (f->lfFaceName[0] == L'@') return 1; // turned for vertical writing
    size_t n = put_utf8(f->lfFaceName, name, sizeof name - 1); name[n] = 0;
    snprintf(row, sizeof row, "\n%s\t", name); // families come once per script
    if (t->p && (strstr(t->p, row) || !strncmp(t->p, row + 1, n + 1))) return 1;
    text_add(t, "%s\t%s\n", name, name);
    return 1;
}
size_t bobs_list(uint32_t what, uint8_t *out, size_t cap) {
    Text t = { 0 };
    switch (what) {
    case BOBS_LIST_MONITORS: EnumDisplayMonitors(NULL, NULL, on_monitor, (LPARAM)&t); break;
    case BOBS_LIST_WINDOWS: EnumWindows(on_window, (LPARAM)&t); break;
    case BOBS_LIST_ENCODERS: list_encoders(&t); break;
    case BOBS_LIST_GPU: {
        RTL_OSVERSIONINFOW v = { sizeof v }; LONG (WINAPI *ask)(RTL_OSVERSIONINFOW *) = (LONG (WINAPI *)(RTL_OSVERSIONINFOW *))(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
        if (ask) ask(&v); // GetVersion answers with what the manifest asks for
        text_add(&t, "%s\t%s\t0\t0\t0\t0\tdriver %s, Windows %lu.%lu.%lu\n", G.software ? "software" : "hardware", G.name, G.driver[0] ? G.driver : "unknown", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
        break;
    }
    case BOBS_LIST_FONTS: {
        LOGFONTW f = { .lfCharSet = DEFAULT_CHARSET }; HDC dc = CreateCompatibleDC(NULL);
        EnumFontFamiliesExW(dc, &f, (FONTENUMPROCW)on_font, (LPARAM)&t, 0); DeleteDC(dc);
        break;
    }
    case BOBS_LIST_CPU: { char row[256]; cpu_row(row, sizeof row); text_add(&t, "%s", row); break; }
    default: list_media_devices(what, &t); break;
    }
    size_t n = copy_out(t.p ? t.p : "", t.n, out, cap);
    free(t.p);
    return n;
}

void bobs_stats_read(const uint8_t *dir, size_t n, bobs_stats *out) {
    FILETIME c, e, k, u; PROCESS_MEMORY_COUNTERS m = { sizeof m }; ULARGE_INTEGER avail = { 0 };
    memset(out, 0, sizeof *out);
    if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u))
        out->cpu_ns = (int64_t)(((uint64_t)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((uint64_t)u.dwHighDateTime << 32 | u.dwLowDateTime)) * 100;
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m)) out->rss = m.WorkingSetSize;
    WCHAR *w = wide(dir, n);
    if (w && GetDiskFreeSpaceExW(w[0] ? w : NULL, &avail, NULL, NULL)) out->disk_free = avail.QuadPart;
    free(w);
    out->cpus = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
}

void trace(const char *fmt, ...) {
    char on[4]; va_list a;
    if (!GetEnvironmentVariableA("BLOOD_OBS_TRACE", on, sizeof on)) return;
    va_start(a, fmt); vfprintf(stderr, fmt, a); va_end(a); fputc('\n', stderr);
}
void bobs_console(void) {
    const DWORD id[3] = { STD_INPUT_HANDLE, STD_OUTPUT_HANDLE, STD_ERROR_HANDLE }; HANDLE had[3]; bool all = true;
    for (int i = 0; i < 3; i++) { had[i] = GetStdHandle(id[i]); if (i && (!had[i] || had[i] == INVALID_HANDLE_VALUE)) all = false; }
    if (all || !AttachConsole(ATTACH_PARENT_PROCESS)) return;
    for (int i = 0; i < 3; i++) if (had[i] && had[i] != INVALID_HANDLE_VALUE) SetStdHandle(id[i], had[i]); // redirections stay
    SetConsoleOutputCP(CP_UTF8);
}
void bobs_input_read(bobs_input *out) {
    POINT p = { 0, 0 }; GetCursorPos(&p);
    memset(out, 0, sizeof *out);
    out->x = (float)p.x; out->y = (float)p.y;
    // Ordinary typing is none of our business: without Ctrl, Alt or Windows held down, only the mouse, Shift and the
    // function keys are asked about. Nothing of this is stored or leaves the program.
    static const uint8_t mods[] = { VK_CONTROL, VK_MENU, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LWIN, VK_RWIN };
    bool held = false;
    for (size_t i = 0; i < sizeof mods; i++) held = held || (GetAsyncKeyState(mods[i]) & 0x8000);
    for (int k = 1; k < 255; k++) {
        bool always = k <= VK_RBUTTON || k == VK_SHIFT || k == VK_LSHIFT || k == VK_RSHIFT || (k >= VK_F1 && k <= VK_F24);
        if ((held || always) && (GetAsyncKeyState(k) & 0x8000)) out->keys[k >> 5] |= 1u << (k & 31);
    }
    out->buttons = (out->keys[0] >> 1) & 3u; // VK_LBUTTON, VK_RBUTTON
}

static WCHAR *cred_name(const uint8_t *name, size_t n) {
    char b[256]; int k = snprintf(b, sizeof b, "Bloodstream/%.*s", (int)(n < 200 ? n : 200), (const char *)name);
    return wide((const uint8_t *)b, (size_t)k);
}
int32_t bobs_secret_set(const uint8_t *name, size_t nn, const uint8_t *val, size_t vn) {
    WCHAR *t = cred_name(name, nn), user[] = L"stream key";
    BOOL ok;
    if (!vn) { ok = CredDeleteW(t, CRED_TYPE_GENERIC, 0) || GetLastError() == ERROR_NOT_FOUND; }
    else {
        CREDENTIALW c = { .Type = CRED_TYPE_GENERIC, .TargetName = t, .CredentialBlobSize = (DWORD)vn, .CredentialBlob = (BYTE *)(uintptr_t)val,
                          .Persist = CRED_PERSIST_LOCAL_MACHINE, .UserName = user };
        ok = CredWriteW(&c, 0);
    }
    free(t);
    return ok ? 0 : fail(-1, "Windows Credential Manager refused the change (%lu)", GetLastError());
}
size_t bobs_secret_get(const uint8_t *name, size_t nn, uint8_t *out, size_t cap) {
    WCHAR *t = cred_name(name, nn); CREDENTIALW *c = NULL; size_t n = 0;
    if (CredReadW(t, CRED_TYPE_GENERIC, 0, &c)) {
        n = copy_out((const char *)c->CredentialBlob, c->CredentialBlobSize, out, cap);
        SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize); CredFree(c);
    }
    free(t);
    return n;
}
