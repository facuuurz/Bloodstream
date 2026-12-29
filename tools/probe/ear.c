// Checks the sound thread of video files (media/native/win/reader.c) on its own, also under Wine: a 1 kHz tone of one second
// followed by one of silence must start, stop and repeat on time and keep its pitch. Build with MinGW-w64:
//   x86_64-w64-mingw32-gcc -municode -std=gnu2x -DUNICODE -D_UNICODE -DINITGUID -Imedia/native/win -Imedia/native tools/probe/ear.c -lmfplat -lmfreadwrite -lmf -lmfuuid -lole32 -lstrmiids -luuid
#include "reader.c"
#include <math.h>
Src g_src[MAX_SRC + 1];
uint32_t src_alloc(void) { g_src[1].used = true; return 1; }
bool src_texture(Src *s, UINT w, UINT h) { (void)s; (void)w; (void)h; return false; }
void src_upload(Src *s, const uint8_t *p, UINT q) { (void)s; (void)p; (void)q; }
void bobs_src_close(uint32_t i) { if (g_src[i].stop) g_src[i].stop(&g_src[i]); }
void text_add(Text *t, const char *f, ...) { (void)t; (void)f; } void text_addw(Text *t, const WCHAR *w) { (void)t; (void)w; }
void list_endpoints(bool s, Text *t) { (void)s; (void)t; }
int fail(int c, const char *f, ...) { (void)f; return c; } int fail_hr(const char *w, HRESULT h) { printf("fail %s %08lx\n", w, (unsigned long)h); return -1; }
void com_ready(void) {} void trace(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); }
int64_t hns_now(void) { LARGE_INTEGER c, q; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&q); return (int64_t)((double)c.QuadPart * 1e7 / (double)q.QuadPart); }
int64_t bobs_now(void) { return hns_now() * 100; }
WCHAR *wide(const uint8_t *p, size_t n) { WCHAR *w = calloc(n + 1, 2); MultiByteToWideChar(CP_UTF8, 0, (const char *)p, (int)n, w, (int)n); return w; }
int wmain(int c, WCHAR **v) {
    (void)c; mf_ready(); Reader *r = calloc(1, sizeof *r); r->name = _wcsdup(v[1]); r->file = r->looped = true; r->heard = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_src[1].used = true; g_src[1].priv = r; g_src[1].stop = reader_stop; r->ear = CreateThread(NULL, 0, ear_main, r, 0, NULL); WaitForSingleObject(r->heard, 3000); Sleep(100);
    int64_t t0 = hns_now(), pass0 = t0; r->zero = t0; r->pass = 1; bool on = false; size_t total = 0; int64_t quiet = 0; double phase = 0, worst = 0; float last = 0; int cross = 0; size_t loud = 0;
    static float buf[96000];
    while (hns_now() - t0 < 70000000LL) {
        Sleep(16); int64_t now = hns_now();
        if (now - pass0 > 20000000LL) { pass0 += 20000000LL; AcquireSRWLockExclusive(&r->lock); r->zero = pass0; r->pass++; ReleaseSRWLockExclusive(&r->lock); }
        size_t n = bobs_src_sound(1, buf, 96000); total += n / 2; float pk = 0;
        for (size_t i = 0; i < n; i += 2) { pk = fmaxf(pk, fabsf(buf[i])); if (fabsf(buf[i]) > .05f) loud++; if (last < 0 && buf[i] >= 0) cross++; last = buf[i]; }
        double ms = (double)(now - t0) / 1e4; if (pk > .05f) { quiet = now; if (!on) { on = true; printf("on  %.0f ms\n", ms); } } else if (on && now - quiet > 400000) { on = false; printf("off %.0f ms\n", (double)(quiet - t0) / 1e4); }
    }
    (void)phase; (void)worst; printf("frames %u (7 s would be 336000), pitch %.1f Hz while loud\n", (unsigned)total, cross / 4.0); reader_stop(&g_src[1]); printf("stopped cleanly\n"); return 0;
}
