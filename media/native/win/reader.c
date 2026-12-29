// Webcams and video files: a Media Foundation source reader on its own thread keeps the newest BGRA frame ready.
#include "host.h"
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

void list_endpoints(bool speakers, Text *t);

bool mf_ready(void) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT; static HRESULT hr; BOOL pending;
    if (InitOnceBeginInitialize(&once, 0, &pending, NULL) && pending) { com_ready(); hr = MFStartup(MF_VERSION, MFSTARTUP_FULL); InitOnceComplete(&once, 0, NULL); }
    if (FAILED(hr)) fail_hr("Media Foundation (on N editions install the Media Feature Pack)", hr);
    return SUCCEEDED(hr);
}

static const GUID TIME_100NS = { 0 };

typedef struct Reader {
    WCHAR *name; bool file, looped; volatile LONG quit; HANDLE thread;
    SRWLOCK lock; uint8_t *px; size_t cap; UINT w, h; uint64_t seq, shown; volatile LONG lost;
} Reader;

static void each_camera(void (*fn)(void *, const WCHAR *, const WCHAR *, IMFActivate *), void *arg) {
    IMFAttributes *a = NULL; IMFActivate **d = NULL; UINT32 n = 0;
    if (!mf_ready() || FAILED(MFCreateAttributes(&a, 1))) return;
    IMFAttributes_SetGUID(a, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    if (SUCCEEDED(MFEnumDeviceSources(a, &d, &n)))
        for (UINT32 i = 0; i < n; i++) {
            WCHAR *name = NULL, *link = NULL; UINT32 l;
            IMFActivate_GetAllocatedString(d[i], &MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &l);
            IMFActivate_GetAllocatedString(d[i], &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, &link, &l);
            if (link) fn(arg, link, name ? name : L"Camera", d[i]);
            CoTaskMemFree(name); CoTaskMemFree(link); RELEASE(d[i]);
        }
    CoTaskMemFree(d); RELEASE(a);
}
static void add_camera(void *t, const WCHAR *link, const WCHAR *name, IMFActivate *a) { (void)a; text_addw(t, link); text_add(t, "\t"); text_addw(t, name); text_add(t, "\n"); }
void list_media_devices(uint32_t what, Text *t) {
    if (what == BOBS_LIST_WEBCAMS) each_camera(add_camera, t);
    else if (what == BOBS_LIST_MICS || what == BOBS_LIST_SPEAKERS) list_endpoints(what == BOBS_LIST_SPEAKERS, t);
}
typedef struct Pick { const WCHAR *want; IMFMediaSource *src; } Pick;
static void pick_camera(void *arg, const WCHAR *link, const WCHAR *name, IMFActivate *a) {
    Pick *p = arg; (void)name;
    if (!p->src && (!p->want[0] || !lstrcmpiW(p->want, link))) IMFActivate_ActivateObject(a, &IID_IMFMediaSource, (void **)&p->src);
}

static IMFSourceReader *open_reader(Reader *r) {
    IMFAttributes *a = NULL; IMFSourceReader *rd = NULL; IMFMediaType *t = NULL; Pick p = { r->name, NULL };
    MFCreateAttributes(&a, 2);
    IMFAttributes_SetUINT32(a, &MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
    HRESULT hr;
    if (r->file) hr = MFCreateSourceReaderFromURL(r->name, a, &rd);
    else { each_camera(pick_camera, &p); hr = p.src ? MFCreateSourceReaderFromMediaSource(p.src, a, &rd) : MF_E_NOT_FOUND; }
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetStreamSelection(rd, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetStreamSelection(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
    if (SUCCEEDED(hr) && !r->file) { // prefer the camera mode closest to 1280x720 at 30 fps or better
        double best = 1e18; IMFMediaType *n = NULL, *pick = NULL;
        for (DWORD i = 0; SUCCEEDED(IMFSourceReader_GetNativeMediaType(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, i, &n)); i++) {
            UINT64 sz = 0, fr = 0; IMFMediaType_GetUINT64(n, &MF_MT_FRAME_SIZE, &sz); IMFMediaType_GetUINT64(n, &MF_MT_FRAME_RATE, &fr);
            double w = (double)(sz >> 32), h = (double)(UINT32)sz, f = (UINT32)fr ? (double)(fr >> 32) / (UINT32)fr : 1, cost = (w > 1280 ? w - 1280 : (1280 - w) * 2) + (h > 720 ? h - 720 : 720 - h) + (f < 29 ? (30 - f) * 200 : 0);
            if (cost < best) { best = cost; RELEASE(pick); pick = n; } else RELEASE(n);
            n = NULL;
        }
        if (pick) IMFSourceReader_SetCurrentMediaType(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, pick);
        RELEASE(pick);
    }
    if (SUCCEEDED(hr)) hr = MFCreateMediaType(&t);
    if (SUCCEEDED(hr)) {
        IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFVideoFormat_RGB32);
        hr = IMFSourceReader_SetCurrentMediaType(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, NULL, t);
    }
    RELEASE(t); RELEASE(a); RELEASE(p.src);
    if (FAILED(hr)) { RELEASE(rd); fail_hr(r->file ? "Opening the video file" : "Opening the camera", hr); }
    return rd;
}
static void frame_size(IMFSourceReader *rd, UINT *w, UINT *h, LONG *stride) {
    IMFMediaType *t = NULL; UINT64 sz = 0; UINT32 st = 0;
    if (FAILED(IMFSourceReader_GetCurrentMediaType(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &t))) return;
    IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &sz); *w = (UINT)(sz >> 32); *h = (UINT)sz;
    *stride = SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_DEFAULT_STRIDE, &st)) ? (LONG)st : (LONG)*w * 4;
    RELEASE(t);
}
static void keep(Reader *r, IMFSample *s, UINT w, UINT h, LONG stride) {
    IMFMediaBuffer *b = NULL; IMF2DBuffer *b2 = NULL; BYTE *p = NULL; LONG pitch = stride; DWORD len = 0; size_t need = (size_t)w * h * 4;
    if (!w || !h || FAILED(IMFSample_ConvertToContiguousBuffer(s, &b))) return;
    bool two = SUCCEEDED(IMFMediaBuffer_QueryInterface(b, &IID_IMF2DBuffer, (void **)&b2)) && SUCCEEDED(IMF2DBuffer_Lock2D(b2, &p, &pitch));
    if (!two && SUCCEEDED(IMFMediaBuffer_Lock(b, &p, NULL, &len))) { if (len < need) { IMFMediaBuffer_Unlock(b); p = NULL; } else if (stride < 0) p += (size_t)(h - 1) * (size_t)-stride; }
    if (p) {
        AcquireSRWLockExclusive(&r->lock);
        if (r->cap < need) { free(r->px); r->px = malloc(need); r->cap = r->px ? need : 0; }
        if (r->px) { for (UINT y = 0; y < h; y++) memcpy(r->px + (size_t)y * w * 4, p + (ptrdiff_t)y * pitch, (size_t)w * 4); r->w = w; r->h = h; r->seq++; }
        ReleaseSRWLockExclusive(&r->lock);
        if (two) IMF2DBuffer_Unlock2D(b2); else IMFMediaBuffer_Unlock(b);
    }
    RELEASE(b2); RELEASE(b);
}
static DWORD WINAPI reader_main(LPVOID arg) {
    Reader *r = arg; UINT w = 0, h = 0; LONG stride = 0; LONGLONG first = -1; int64_t t0 = 0;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMFSourceReader *rd = open_reader(r);
    if (rd) frame_size(rd, &w, &h, &stride); else r->lost = 1;
    while (rd && !r->quit) {
        DWORD fl = 0; LONGLONG ts = 0; IMFSample *s = NULL;
        HRESULT hr = IMFSourceReader_ReadSample(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, NULL, &fl, &ts, &s);
        if (FAILED(hr) || (fl & MF_SOURCE_READERF_ERROR)) { r->lost = 1; break; }
        if (fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) frame_size(rd, &w, &h, &stride);
        if (s) {
            if (r->file) { // play at the file's own pace
                if (first < 0) { first = ts; t0 = hns_now(); }
                while (!r->quit && hns_now() - t0 < ts - first) Sleep(1);
            }
            keep(r, s, w, h, stride); RELEASE(s);
        }
        if (fl & MF_SOURCE_READERF_ENDOFSTREAM) {
            if (!r->looped) break;
            PROPVARIANT v; memset(&v, 0, sizeof v); v.vt = VT_I8; first = -1;
            if (FAILED(IMFSourceReader_SetCurrentPosition(rd, &TIME_100NS, &v))) break;
        }
    }
    RELEASE(rd); CoUninitialize();
    return 0;
}
static void reader_pump(Src *s) {
    Reader *r = s->priv;
    AcquireSRWLockShared(&r->lock);
    if (r->px && r->seq != r->shown && src_texture(s, r->w, r->h)) { src_upload(s, r->px, r->w * 4); r->shown = r->seq; }
    ReleaseSRWLockShared(&r->lock);
    if (r->lost) s->state = 2;
}
static void reader_stop(Src *s) {
    Reader *r = s->priv;
    InterlockedExchange(&r->quit, 1);
    if (r->thread) {
        DWORD done = WaitForSingleObject(r->thread, 3000); CloseHandle(r->thread);
        if (done != WAIT_OBJECT_0) return; // a stuck camera driver still uses this memory: leave it to the thread
    }
    free(r->px); free(r->name); free(r);
}
static uint32_t reader_start(const uint8_t *id, size_t n, bool file, bool looped) {
    uint32_t h = mf_ready() ? src_alloc() : 0;
    if (!h) return 0;
    Src *s = &g_src[h]; Reader *r = calloc(1, sizeof *r);
    if (!r) { bobs_src_close(h); return 0; }
    r->name = wide(id, n); r->file = file; r->looped = looped;
    s->priv = r; s->pump = reader_pump; s->stop = reader_stop; s->opaque = true;
    r->thread = CreateThread(NULL, 0, reader_main, r, 0, NULL);
    return h;
}
uint32_t bobs_src_webcam(const uint8_t *id, size_t n) { return reader_start(id, n, false, false); }
uint32_t bobs_src_media(const uint8_t *path, size_t n, uint32_t looped) { return reader_start(path, n, true, looped != 0); }
