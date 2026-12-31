// Monitor and window capture: Windows Graphics Capture first, DXGI desktop duplication as the fallback for monitors.
#include "host.h"
#include <roapi.h>
#include <winstring.h>

typedef struct Size32 { INT32 w, h; } Size32;
typedef struct Com { void **v; } Com;
#define SLOT(o, i, ...) ((HRESULT (STDMETHODCALLTYPE *)(void *, ##__VA_ARGS__))((Com *)(o))->v[i])
// Vtable slots: IUnknown takes 0..2 and IInspectable 3..5, so the first method of a WinRT interface is 6.
enum { ITEM_SIZE = 7, POOL_RECREATE = 6, POOL_NEXT = 7, POOL_SESSION = 10, FRAME_SURFACE = 6, FRAME_SIZE = 8, SESSION_START = 6, STATICS_CREATE = 6, PUT_FLAG = 7, CLOSE = 6, INTEROP_WINDOW = 3, INTEROP_MONITOR = 4, ACCESS_GET = 3 };
#define BGRA8 87

static const GUID IID_Item = { 0x79c3f95b, 0x31f7, 0x4ec2, { 0xa4, 0x64, 0x63, 0x2e, 0xf5, 0xd3, 0x07, 0x60 } };
static const GUID IID_ItemInterop = { 0x3628e81b, 0x3cac, 0x4c60, { 0xb7, 0xf4, 0x23, 0xce, 0x0e, 0x0c, 0x33, 0x56 } };
static const GUID IID_PoolStatics2 = { 0x589b103f, 0x6bbc, 0x5df5, { 0xa9, 0x91, 0x02, 0xe2, 0x8b, 0x3b, 0x66, 0xd5 } };
static const GUID IID_Session2 = { 0x2c39ae40, 0x7d2e, 0x5044, { 0x80, 0x4e, 0x8b, 0x67, 0x99, 0xd4, 0xcf, 0x9e } };
static const GUID IID_Session3 = { 0xf2cdd966, 0x22ae, 0x5ea1, { 0x95, 0x96, 0x3a, 0x28, 0x93, 0x44, 0xc3, 0xbe } };
static const GUID IID_Closable = { 0x30d5a829, 0x7fa4, 0x4026, { 0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e } };
static const GUID IID_Access = { 0xa9b3d012, 0x3df2, 0x4ee3, { 0xb8, 0xd1, 0x86, 0x95, 0xf4, 0x57, 0xd3, 0xc1 } };

typedef struct Cap {
    IUnknown *item, *pool, *session, *device;
    HWND hwnd; HMONITOR mon; // what is captured; one of them is NULL
    Size32 size;
    // Desktop duplication
    bool bordered; // Windows insists on its yellow frame
    IDXGIOutputDuplication *dup; IDXGIOutput1 *out; RECT desk; int64_t retry;
    ID3D11Texture2D *clean;
} Cap;

static IUnknown *factory(const WCHAR *cls, const GUID *iid) {
    HSTRING s = NULL; void *f = NULL;
    if (FAILED(WindowsCreateString(cls, (UINT32)wcslen(cls), &s))) return NULL;
    RoGetActivationFactory(s, iid, &f); WindowsDeleteString(s);
    return f;
}
static void close_rt(IUnknown **o) {
    if (!*o) return;
    void *c = NULL;
    if (SUCCEEDED(IUnknown_QueryInterface(*o, &IID_Closable, &c))) { SLOT(c, CLOSE)(c); RELEASE(c); }
    RELEASE(*o);
}
static HRESULT put_flag(IUnknown *session, const GUID *iid, boolean on) {
    void *s = NULL; HRESULT hr = IUnknown_QueryInterface(session, iid, &s);
    if (SUCCEEDED(hr)) { hr = SLOT(s, PUT_FLAG, boolean)(s, on); RELEASE(s); }
    return hr;
}
// Windows 11 lets an app drop the yellow border only after asking for the right to do so.
static bool ask_borderless(void) {
    static bool asked, granted; enum { REQUEST = 6, BORDERLESS = 0 };
    static const GUID IID_AccessStatics = { 0x743ed370, 0x06ec, 0x5040, { 0xa5, 0x8a, 0x90, 0x1f, 0x0f, 0x75, 0x70, 0x95 } };
    if (asked) return granted;
    asked = true;
    IUnknown *f = factory(L"Windows.Graphics.Capture.GraphicsCaptureAccess", &IID_AccessStatics), *op = NULL; void *info = NULL;
    static const GUID IID_AsyncInfo = { 0x00000036, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
    if (f && SUCCEEDED(SLOT(f, REQUEST, INT32, IUnknown **)(f, BORDERLESS, &op)) && op && SUCCEEDED(IUnknown_QueryInterface(op, &IID_AsyncInfo, &info))) {
        INT32 status = 0; // answered by a system process, without a prompt for desktop apps
        for (int i = 0; i < 100 && status == 0; i++) { if (FAILED(SLOT(info, 7, INT32 *)(info, &status))) break; if (status == 0) Sleep(10); }
        INT32 access = -1; HRESULT hr = status == 1 ? SLOT(op, 8, INT32 *)(op, &access) : E_FAIL;
        granted = SUCCEEDED(hr) && access == 4; // AppCapabilityAccessStatus.Allowed
        trace("borderless capture: async %d, answer %d", (int)status, (int)access);
        RELEASE(info);
    }
    RELEASE(op); RELEASE(f);
    return granted;
}
static HRESULT rt_device(IUnknown **out) {
    typedef HRESULT (WINAPI *Make)(IDXGIDevice *, IUnknown **);
    Make make = (Make)(void *)GetProcAddress(GetModuleHandleW(L"d3d11.dll"), "CreateDirect3D11DeviceFromDXGIDevice");
    IDXGIDevice *dx = NULL;
    if (!make) return E_NOTIMPL;
    HRESULT hr = ID3D11Device_QueryInterface(G.dev, &IID_IDXGIDevice, (void **)&dx);
    if (SUCCEEDED(hr)) hr = make(dx, out);
    RELEASE(dx);
    return hr;
}

static void wgc_stop(Src *s) {
    Cap *c = s->priv;
    if (!c) return;
    close_rt(&c->session); close_rt(&c->pool); RELEASE(c->item); RELEASE(c->device);
    free(c); s->priv = NULL;
}
static void wgc_pump(Src *s) {
    Cap *c = s->priv; IUnknown *frame = NULL, *next = NULL;
    if (c->hwnd && !IsWindow(c->hwnd)) { s->state = 2; return; }
    while (SUCCEEDED(SLOT(c->pool, POOL_NEXT, IUnknown **)(c->pool, &next)) && next) { close_rt(&frame); frame = next; next = NULL; }
    if (!frame) { // a display that was unplugged sends nothing more, and says nothing
        MONITORINFO mi = { sizeof mi };
        if (c->mon && !GetMonitorInfoW(c->mon, &mi)) s->state = 2;
        return;
    }
    Size32 size = c->size; IUnknown *surf = NULL, *acc = NULL; ID3D11Texture2D *tex = NULL;
    SLOT(frame, FRAME_SIZE, Size32 *)(frame, &size);
    if (SUCCEEDED(SLOT(frame, FRAME_SURFACE, IUnknown **)(frame, &surf)) && surf && SUCCEEDED(IUnknown_QueryInterface(surf, &IID_Access, (void **)&acc))
        && SUCCEEDED(SLOT(acc, ACCESS_GET, REFIID, void **)(acc, &IID_ID3D11Texture2D, (void **)&tex))) {
        D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc(tex, &d);
        UINT w = min((UINT)max(size.w, 1), d.Width), h = min((UINT)max(size.h, 1), d.Height);
        if (src_texture(s, w, h)) {
            D3D11_BOX b = { 0, 0, 0, w, h, 1 };
            ID3D11DeviceContext_CopySubresourceRegion(G.ctx, (ID3D11Resource *)s->tex, 0, 0, 0, 0, (ID3D11Resource *)tex, 0, &b);
            s->frames++; s->state = 1;
        }
    }
    RELEASE(tex); RELEASE(acc); RELEASE(surf); close_rt(&frame);
    if ((size.w != c->size.w || size.h != c->size.h) && size.w > 0 && size.h > 0) {
        c->size = size;
        SLOT(c->pool, POOL_RECREATE, void *, INT32, INT32, Size32)(c->pool, c->device, BGRA8, 2, size);
    }
}
static bool wgc_start(Src *s, HMONITOR mon, HWND hwnd, bool cursor) {
    Cap *c = calloc(1, sizeof *c); IUnknown *interop = NULL, *statics = NULL; HRESULT hr = E_NOINTERFACE;
    if (!c) return false;
    c->hwnd = hwnd; c->mon = mon; s->priv = c;
    interop = factory(L"Windows.Graphics.Capture.GraphicsCaptureItem", &IID_ItemInterop);
    statics = factory(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool", &IID_PoolStatics2);
    if (interop && statics) {
        hr = hwnd ? SLOT(interop, INTEROP_WINDOW, HWND, REFIID, void **)(interop, hwnd, &IID_Item, (void **)&c->item)
                  : SLOT(interop, INTEROP_MONITOR, HMONITOR, REFIID, void **)(interop, mon, &IID_Item, (void **)&c->item);
        if (SUCCEEDED(hr)) hr = SLOT(c->item, ITEM_SIZE, Size32 *)(c->item, &c->size);
        if (SUCCEEDED(hr)) hr = rt_device(&c->device);
        if (SUCCEEDED(hr)) hr = SLOT(statics, STATICS_CREATE, void *, INT32, INT32, Size32, void **)(statics, c->device, BGRA8, 2, c->size, (void **)&c->pool);
        if (SUCCEEDED(hr)) hr = SLOT(c->pool, POOL_SESSION, void *, void **)(c->pool, c->item, (void **)&c->session);
        if (SUCCEEDED(hr)) {
            put_flag(c->session, &IID_Session2, cursor);
            bool granted = ask_borderless();
            HRESULT put = put_flag(c->session, &IID_Session3, FALSE); // no yellow border where Windows 11 allows it
            c->bordered = !granted || FAILED(put);
            trace("borderless capture: set %08lx", (unsigned long)put);
            hr = SLOT(c->session, SESSION_START)(c->session);
        }
    }
    RELEASE(interop); RELEASE(statics);
    if (FAILED(hr)) { wgc_stop(s); fail_hr("Windows Graphics Capture", hr); return false; }
    s->pump = wgc_pump; s->stop = wgc_stop; s->opaque = true;
    return true;
}

static void dup_stop(Src *s) {
    Cap *c = s->priv;
    if (!c) return;
    RELEASE(c->dup); RELEASE(c->out); RELEASE(c->clean); free(c); s->priv = NULL;
}
static void draw_cursor(Src *s, const Cap *c) {
    CURSORINFO ci = { sizeof ci }; ICONINFO ii; IDXGISurface1 *surf = NULL; HDC dc;
    if (!GetCursorInfo(&ci) || !(ci.flags & CURSOR_SHOWING) || !GetIconInfo(ci.hCursor, &ii)) return;
    if (SUCCEEDED(ID3D11Texture2D_QueryInterface(s->tex, &IID_IDXGISurface1, (void **)&surf))) {
        if (SUCCEEDED(IDXGISurface1_GetDC(surf, FALSE, &dc))) {
            DrawIconEx(dc, ci.ptScreenPos.x - c->desk.left - (int)ii.xHotspot, ci.ptScreenPos.y - c->desk.top - (int)ii.yHotspot, ci.hCursor, 0, 0, 0, NULL, DI_NORMAL);
            IDXGISurface1_ReleaseDC(surf, NULL);
        }
        RELEASE(surf);
    }
    DeleteObject(ii.hbmColor); DeleteObject(ii.hbmMask);
}
static bool dup_texture(Src *s, Cap *c, UINT w, UINT h) {
    if (s->tex && s->w == w && s->h == h) return true;
    RELEASE(s->srv); RELEASE(s->tex); RELEASE(c->clean);
    D3D11_TEXTURE2D_DESC d = { .Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = { 1, 0 },
                               .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, .MiscFlags = D3D11_RESOURCE_MISC_GDI_COMPATIBLE };
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &d, NULL, &s->tex))) return false;
    ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)s->tex, NULL, &s->srv);
    d.MiscFlags = 0; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; ID3D11Device_CreateTexture2D(G.dev, &d, NULL, &c->clean);
    s->w = w; s->h = h;
    return s->srv && c->clean;
}
static void dup_pump(Src *s) {
    Cap *c = s->priv; DXGI_OUTDUPL_FRAME_INFO fi; IDXGIResource *r = NULL; ID3D11Texture2D *t = NULL;
    if (!c->dup) { // lost to a mode change, UAC prompt or lock screen: retry twice a second
        if (bobs_now() < c->retry) return;
        c->retry = bobs_now() + 500000000LL;
        if (FAILED(IDXGIOutput1_DuplicateOutput(c->out, (IUnknown *)G.dev, &c->dup))) { s->state = 2; return; }
    }
    HRESULT hr = IDXGIOutputDuplication_AcquireNextFrame(c->dup, 0, &fi, &r);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) return;
    if (FAILED(hr)) { RELEASE(c->dup); return; }
    if (SUCCEEDED(IDXGIResource_QueryInterface(r, &IID_ID3D11Texture2D, (void **)&t))) {
        D3D11_TEXTURE2D_DESC d; ID3D11Texture2D_GetDesc(t, &d);
        if (d.Format == DXGI_FORMAT_B8G8R8A8_UNORM && dup_texture(s, c, d.Width, d.Height)) {
            if (fi.LastPresentTime.QuadPart || !s->frames) ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)c->clean, (ID3D11Resource *)t);
            ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)s->tex, (ID3D11Resource *)c->clean);
            if (s->cursor) draw_cursor(s, c);
            s->frames++; s->state = 1;
        }
        RELEASE(t);
    }
    RELEASE(r);
    IDXGIOutputDuplication_ReleaseFrame(c->dup);
}
static bool dup_start(Src *s, HMONITOR mon) {
    Cap *c = calloc(1, sizeof *c); IDXGIDevice *dx = NULL; IDXGIAdapter *ad = NULL; IDXGIOutput *o = NULL; HRESULT hr = E_FAIL;
    if (!c) return false;
    s->priv = c;
    if (SUCCEEDED(ID3D11Device_QueryInterface(G.dev, &IID_IDXGIDevice, (void **)&dx)) && SUCCEEDED(IDXGIDevice_GetAdapter(dx, &ad))) {
        for (UINT i = 0; !c->out && IDXGIAdapter_EnumOutputs(ad, i, &o) == S_OK; i++) {
            DXGI_OUTPUT_DESC d; IDXGIOutput_GetDesc(o, &d);
            if (d.Monitor == mon && d.Rotation <= DXGI_MODE_ROTATION_IDENTITY) { // turned screens arrive sideways: leave them to WGC
                c->desk = d.DesktopCoordinates; IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput1, (void **)&c->out); }
            RELEASE(o);
        }
        if (c->out) hr = IDXGIOutput1_DuplicateOutput(c->out, (IUnknown *)G.dev, &c->dup);
    }
    RELEASE(ad); RELEASE(dx);
    if (FAILED(hr)) { dup_stop(s); fail_hr("Desktop duplication", hr); return false; }
    s->pump = dup_pump; s->stop = dup_stop; s->opaque = true;
    return true;
}

typedef struct Find { WCHAR *name; HMONITOR found; } Find;
static BOOL CALLBACK find_monitor(HMONITOR m, HDC dc, LPRECT r, LPARAM lp) {
    (void)dc; (void)r; Find *f = (Find *)lp; MONITORINFOEXW mi; mi.cbSize = sizeof mi;
    if (GetMonitorInfoW(m, (MONITORINFO *)&mi) && !lstrcmpiW(mi.szDevice, f->name)) { f->found = m; return FALSE; }
    return TRUE;
}

uint32_t bobs_src_monitor(const uint8_t *id, size_t n, uint32_t cursor) {
    Find f = { wide(id, n), NULL }; char pick[16] = "";
    if (f.name && f.name[0]) EnumDisplayMonitors(NULL, NULL, find_monitor, (LPARAM)&f);
    free(f.name);
    // Only an empty name means the main display. One that is unplugged must not turn into another screen on air.
    if (!f.found && n) { fail(-1, "that display is not connected"); return 0; }
    if (!f.found) f.found = MonitorFromPoint((POINT){ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    uint32_t h = src_alloc();
    if (!h) return 0;
    Src *s = &g_src[h]; s->cursor = cursor != 0;
    GetEnvironmentVariableA("BLOOD_OBS_CAPTURE", pick, sizeof pick); // "dxgi" forces desktop duplication
    if (strcmp(pick, "dxgi") && wgc_start(s, f.found, NULL, cursor != 0)) {
        if (!((Cap *)s->priv)->bordered || !strcmp(pick, "wgc")) return h;
        wgc_stop(s); // desktop duplication draws no frame
        if (dup_start(s, f.found)) return h;
        if (wgc_start(s, f.found, NULL, cursor != 0)) return h;
    } else if (dup_start(s, f.found)) return h;
    bobs_src_close(h);
    return 0;
}
uint32_t bobs_src_window(uint64_t hwnd, uint32_t cursor) {
    HWND w = (HWND)(uintptr_t)hwnd;
    if (!IsWindow(w)) { fail(-1, "that window is closed"); return 0; }
    uint32_t h = src_alloc();
    if (h && !wgc_start(&g_src[h], NULL, w, cursor != 0)) { bobs_src_close(h); return 0; }
    return h;
}
