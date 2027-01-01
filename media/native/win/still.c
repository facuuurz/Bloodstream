// Still sources: images through WIC and text through GDI.
#include "host.h"
#include "outline.h"
#include <wincodec.h>

static uint32_t still(const uint8_t *px, UINT w, UINT h) {
    uint32_t id = src_alloc();
    if (!id) return 0;
    if (!src_texture(&g_src[id], w, h)) { bobs_src_close(id); fail(-1, "not enough GPU memory for a %ux%u picture", w, h); return 0; }
    src_upload(&g_src[id], px, w * 4);
    return id;
}

uint32_t bobs_src_pixels(const uint8_t *bgra, size_t n, uint32_t w, uint32_t h) { return w && h && w <= 8192 && h <= 8192 && n >= (size_t)w * h * 4 ? still(bgra, w, h) : 0; }

uint32_t bobs_src_image(const uint8_t *path, size_t n) {
    IWICImagingFactory *f = NULL; IWICBitmapDecoder *d = NULL; IWICBitmapFrameDecode *fr = NULL; IWICFormatConverter *cv = NULL; IWICBitmapScaler *sc = NULL;
    WCHAR *w = wide(path, n); UINT iw = 0, ih = 0; uint8_t *px = NULL; uint32_t id = 0;
    com_ready();
    HRESULT hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void **)&f);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateDecoderFromFilename(f, w, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d);
    if (SUCCEEDED(hr)) hr = IWICBitmapDecoder_GetFrame(d, 0, &fr);
    if (SUCCEEDED(hr)) hr = IWICBitmapFrameDecode_GetSize(fr, &iw, &ih);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateFormatConverter(f, &cv);
    IWICBitmapSource *src = (IWICBitmapSource *)fr;
    if (SUCCEEDED(hr) && (iw > 8192 || ih > 8192)) {
        double k = 8192.0 / (iw > ih ? iw : ih); iw = (UINT)(iw * k); ih = (UINT)(ih * k); if (!iw) iw = 1; if (!ih) ih = 1;
        hr = IWICImagingFactory_CreateBitmapScaler(f, &sc);
        if (SUCCEEDED(hr)) hr = IWICBitmapScaler_Initialize(sc, src, iw, ih, WICBitmapInterpolationModeFant);
        src = (IWICBitmapSource *)sc;
    }
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_Initialize(cv, src, &GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, NULL, 0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr) && !(px = malloc((size_t)iw * ih * 4))) hr = E_OUTOFMEMORY;
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_CopyPixels(cv, NULL, iw * 4, iw * ih * 4, px);
    if (SUCCEEDED(hr)) id = still(px, iw, ih); else fail_hr("Opening the image", hr);
    free(px); free(w); RELEASE(cv); RELEASE(sc); RELEASE(fr); RELEASE(d); RELEASE(f);
    return id;
}

uint32_t bobs_src_text(const uint8_t *str, size_t n, const uint8_t *font, size_t fn, uint32_t px, uint32_t rgba, uint32_t line, uint32_t line_rgba) {
    WCHAR *text = wide(str, n), *face = wide(font, fn); uint32_t id = 0;
    HDC dc = CreateCompatibleDC(NULL);
    if (px < 6) px = 6;
    if (px > 600) px = 600;
    HFONT f = CreateFontW(-(int)px, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face && face[0] ? face : L"Segoe UI");
    HGDIOBJ of = SelectObject(dc, f); RECT r = { 0, 0, 0, 0 };
    DrawTextW(dc, text && text[0] ? text : L" ", -1, &r, DT_CALCRECT | DT_NOPREFIX);
    if (line > OUTLINE_MAX) line = OUTLINE_MAX;
    int pad = (int)line, w = min(max(r.right, 1) + (int)px / 4 + 2 * pad, 8192), h = min(max(r.bottom, 1) + 2 * pad, 8192);
    BITMAPINFO bi = { .bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB } }; void *bits = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (bm && bits) {
        HGDIOBJ ob = SelectObject(dc, bm);
        SetTextColor(dc, RGB(255, 255, 255)); SetBkMode(dc, TRANSPARENT);
        r.left = (int)px / 8 + pad; r.top = pad; r.right = w; r.bottom = h; DrawTextW(dc, text, -1, &r, DT_NOPREFIX); GdiFlush();
        uint8_t *p = bits;
        for (size_t i = 0; i < (size_t)w * (size_t)h; i++, p += 4) {
            uint8_t a = p[1]; p[0] = (uint8_t)(rgba >> 8); p[1] = (uint8_t)(rgba >> 16); p[2] = (uint8_t)(rgba >> 24); p[3] = (uint8_t)(a * (rgba & 255) / 255);
        }
        text_outline(bits, w, h, line, line_rgba);
        id = still(bits, (UINT)w, (UINT)h);
        SelectObject(dc, ob);
    } else fail(-1, "text is too large to draw");
    SelectObject(dc, of); if (bm) DeleteObject(bm); DeleteObject(f); DeleteDC(dc); free(text); free(face);
    return id;
}
