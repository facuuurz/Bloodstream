// Native file dialogs and Explorer. The calling thread is the UI thread.
#include "host.h"
#include <wchar.h>
#include <shellapi.h>
#include <shobjidl.h>

size_t bobs_pick(uint32_t kind, const uint8_t *title, size_t n, uint8_t *out, size_t cap) {
    static const COMDLG_FILTERSPEC images = { L"Images", L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff" }, videos = { L"Videos", L"*.mp4;*.mov;*.m4v;*.mkv;*.avi;*.wmv" };
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog *d = NULL; IShellItem *it = NULL; PWSTR path = NULL; WCHAR *t = wide(title, n); size_t got = 0;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d);
    if (SUCCEEDED(hr)) {
        FILEOPENDIALOGOPTIONS o = 0; IFileOpenDialog_GetOptions(d, &o);
        IFileOpenDialog_SetOptions(d, o | FOS_FORCEFILESYSTEM | (kind == 2 ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
        if (kind != 2) IFileOpenDialog_SetFileTypes(d, 1, kind ? &videos : &images);
        IFileOpenDialog_SetTitle(d, t);
        hr = IFileOpenDialog_Show(d, GetActiveWindow());
        if (SUCCEEDED(hr)) hr = IFileOpenDialog_GetResult(d, &it);
        if (SUCCEEDED(hr)) hr = IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &path);
        if (SUCCEEDED(hr)) { char b[4096]; b[0] = 0; got = copy_out(b, put_utf8(path, b, sizeof b), out, cap); }
    }
    CoTaskMemFree(path); RELEASE(it); RELEASE(d); free(t);
    if (SUCCEEDED(init)) CoUninitialize();
    return got;
}
// By its full path: a bare "explorer.exe" could be one that lies next to the program.
static void explorer(const WCHAR *arg) {
    WCHAR exe[MAX_PATH + 16]; UINT k = GetWindowsDirectoryW(exe, MAX_PATH);
    if (!k || k >= MAX_PATH) return;
    wcscpy(exe + k, L"\\explorer.exe");
    ShellExecuteW(NULL, L"open", exe, arg, NULL, SW_SHOWNORMAL);
}
void bobs_reveal(const uint8_t *path, size_t n) {
    WCHAR *w = wide(path, n);
    if (!w) return;
    for (WCHAR *c = w; c && *c; c++) if (*c == L'/') *c = L'\\';
    DWORD a = GetFileAttributesW(w);
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) explorer(w);
    else if (a != INVALID_FILE_ATTRIBUTES) {
        size_t k = wcslen(w) + 16; WCHAR *arg = malloc(k * sizeof *arg); // file names cannot contain quotes
        if (arg) { swprintf(arg, k, L"/select,\"%ls\"", w); explorer(arg); free(arg); }
    }
    free(w);
}
void bobs_launch(const uint8_t *path, size_t n) { // only files this program recorded
    WCHAR *w = wide(path, n); const WCHAR *dot = w ? wcsrchr(w, L'.') : NULL;
    if (dot && (!_wcsicmp(dot, L".mp4") || !_wcsicmp(dot, L".mkv"))) ShellExecuteW(NULL, L"open", w, NULL, NULL, SW_SHOWNORMAL);
    free(w);
}
void bobs_alert(const uint8_t *text, size_t n) { WCHAR *w = wide(text, n); MessageBoxW(NULL, w ? w : L"", L"Bloodstream", MB_OK | MB_ICONERROR); free(w); }
int32_t bobs_only_one(void) {
    CreateMutexW(NULL, FALSE, L"Local\\Blood OBS studio"); // kept until the process ends
    if (GetLastError() != ERROR_ALREADY_EXISTS) return 1;
    HWND w = FindWindowW(NULL, L"Bloodstream");
    if (!w) w = FindWindowW(NULL, L"Blood OBS");
    if (w) { if (IsIconic(w)) ShowWindow(w, SW_RESTORE); SetForegroundWindow(w); }
    return 0;
}
// Bloodstream only watches the keyboard, so a taken shortcut would do two things at once. Registering tells who was first.
int32_t bobs_hotkey_free(uint32_t mods, uint32_t vk) {
    const int id = 0xB57; UINT m = 0x4000 /* MOD_NOREPEAT */ | (mods & 1 ? MOD_CONTROL : 0) | (mods & 2 ? MOD_ALT : 0) | (mods & 4 ? MOD_SHIFT : 0);
    if (!RegisterHotKey(NULL, id, m, vk)) return GetLastError() != ERROR_HOTKEY_ALREADY_REGISTERED;
    UnregisterHotKey(NULL, id);
    return 1;
}
static BOOL CALLBACK cloak_window(HWND w, LPARAM on) {
    DWORD pid = 0; GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(w)) SetWindowDisplayAffinity(w, on ? 0x11 /* WDA_EXCLUDEFROMCAPTURE */ : WDA_NONE);
    return TRUE;
}
void bobs_cloak(uint32_t on) { EnumWindows(cloak_window, (LPARAM)on); }
