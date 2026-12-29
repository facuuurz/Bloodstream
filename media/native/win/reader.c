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
    // Sound of a file, under the same lock: 48 kHz stereo frames from media frame `at`, belonging to one pass of the file.
    HANDLE ear, heard; float *pcm; size_t len; int64_t at; uint32_t ear_pass, pass; int64_t zero; // zero: clock time of media time 0, 0 before the first picture
} Reader;
#define EAR_FRAMES 144000 // decoders may hand over a second at once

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
    trace("%s reader %ls: %08lx", r->file ? "file" : "camera", r->name, (unsigned long)hr);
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
static DWORD WINAPI ear_main(LPVOID arg);
static DWORD WINAPI reader_main(LPVOID arg) {
    Reader *r = arg; UINT w = 0, h = 0; LONG stride = 0; LONGLONG first = -1; int64_t t0 = 0;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMFSourceReader *rd = open_reader(r);
    if (rd) frame_size(rd, &w, &h, &stride); else r->lost = 1;
    if (rd && r->file) { // one after the other: opening the same file twice at once can fail
        r->heard = CreateEventW(NULL, TRUE, FALSE, NULL); r->ear = CreateThread(NULL, 0, ear_main, r, 0, NULL);
        if (r->ear) WaitForSingleObject(r->heard, 2000);
    }
    while (rd && !r->quit) {
        DWORD fl = 0; LONGLONG ts = 0; IMFSample *s = NULL;
        HRESULT hr = IMFSourceReader_ReadSample(rd, (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, NULL, &fl, &ts, &s);
        if (FAILED(hr) || (fl & MF_SOURCE_READERF_ERROR)) { trace("reading a picture: %08lx, flags %lx", (unsigned long)hr, (unsigned long)fl); r->lost = 1; break; }
        if (fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) frame_size(rd, &w, &h, &stride);
        if (s) {
            if (r->file) { // play at the file's own pace
                if (first < 0) {
                    first = ts; t0 = hns_now();
                    AcquireSRWLockExclusive(&r->lock); r->zero = t0 - ts; r->pass++; ReleaseSRWLockExclusive(&r->lock);
                }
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
// Decodes a file's sound a second ahead of the picture, on its own thread and its own reader.
static DWORD WINAPI ear_main(LPVOID arg) {
    Reader *r = arg; IMFSourceReader *rd = NULL; IMFMediaType *t = NULL, *got = NULL; const DWORD st = (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM; UINT32 rate = 0, ch = 0;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    HRESULT hr = MFCreateSourceReaderFromURL(r->name, NULL, &rd);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetStreamSelection(rd, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (SUCCEEDED(hr)) hr = IMFSourceReader_SetStreamSelection(rd, st, TRUE); // fails when the file is silent
    if (SUCCEEDED(hr)) hr = MFCreateMediaType(&t);
    if (SUCCEEDED(hr)) { IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFAudioFormat_Float); hr = IMFSourceReader_SetCurrentMediaType(rd, st, NULL, t); }
    if (SUCCEEDED(hr)) hr = IMFSourceReader_GetCurrentMediaType(rd, st, &got);
    if (SUCCEEDED(hr)) { IMFMediaType_GetUINT32(got, &MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate); IMFMediaType_GetUINT32(got, &MF_MT_AUDIO_NUM_CHANNELS, &ch); }
    float *pcm = malloc(EAR_FRAMES * 2 * sizeof(float)); uint32_t pass = 1; float prev[2] = { 0, 0 }; double pos = 0; int64_t next = -1;
    AcquireSRWLockExclusive(&r->lock); r->pcm = pcm; r->ear_pass = pass; ReleaseSRWLockExclusive(&r->lock);
    SetEvent(r->heard);
    trace("sound of the video: %lu Hz, %lu channels, %08lx", (unsigned long)rate, (unsigned long)ch, (unsigned long)hr);
    while (SUCCEEDED(hr) && pcm && rate && ch && !r->quit) {
        DWORD fl = 0; LONGLONG ts = 0; IMFSample *s = NULL; IMFMediaBuffer *b = NULL; BYTE *p = NULL; DWORD len = 0;
        AcquireSRWLockShared(&r->lock); bool full = r->len > EAR_FRAMES / 3, behind = r->pass > pass; uint32_t now = r->pass; ReleaseSRWLockShared(&r->lock);
        if (full && !behind) { Sleep(5); continue; }
        if (!behind) hr = IMFSourceReader_ReadSample(rd, st, 0, NULL, &fl, &ts, &s);
        if (SUCCEEDED(hr) && s && SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &p, NULL, &len))) {
            const float *in = (const float *)p; size_t n = len / (sizeof(float) * ch); double step = rate / 48000.0;
            AcquireSRWLockExclusive(&r->lock);
            if (next < 0) { r->len = 0; r->at = ts * 48 / 10000; r->ear_pass = pass; pos = 0; prev[0] = prev[1] = 0; next = 0; }
            while (pos < (double)n && r->len < EAR_FRAMES) { // linear interpolation between the last frame of the previous block and this one
                size_t i = (size_t)pos; float f = (float)(pos - (double)i), lr[2];
                for (int c = 0; c < 2; c++) { size_t k = c < (int)ch ? (size_t)c : 0; float a = i ? in[(i - 1) * ch + k] : prev[c]; lr[c] = a + (in[i * ch + k] - a) * f; }
                memcpy(pcm + r->len * 2, lr, sizeof lr); r->len++; pos += step;
            }
            ReleaseSRWLockExclusive(&r->lock);
            pos = pos > (double)n ? pos - (double)n : 0; if (n) { prev[0] = in[(n - 1) * ch]; prev[1] = in[(n - 1) * ch + (ch > 1)]; }
            IMFMediaBuffer_Unlock(b);
        }
        RELEASE(b); RELEASE(s);
        if (behind || (fl & MF_SOURCE_READERF_ENDOFSTREAM)) { // start over when the picture does
            while (!r->quit && !behind) { Sleep(3); AcquireSRWLockShared(&r->lock); behind = r->pass > pass; now = r->pass; ReleaseSRWLockShared(&r->lock); }
            PROPVARIANT v; memset(&v, 0, sizeof v); v.vt = VT_I8; pass = now; next = -1;
            if (r->quit || FAILED(IMFSourceReader_SetCurrentPosition(rd, &TIME_100NS, &v))) break;
        }
    }
    RELEASE(got); RELEASE(t); RELEASE(rd); CoUninitialize();
    return 0;
}
static void reader_stop(Src *s);
size_t bobs_src_sound(uint32_t id, float *out, size_t cap) {
    if (!id || id > MAX_SRC || !g_src[id].used || g_src[id].stop != reader_stop) return 0;
    Reader *r = g_src[id].priv; size_t n = 0;
    AcquireSRWLockExclusive(&r->lock);
    if (r->pcm && r->zero && r->ear_pass == r->pass) {
        int64_t due = (hns_now() - r->zero) * 48 / 10000 - r->at; // frames of the buffer that should have been heard by now
        if (due > (int64_t)r->len) due = (int64_t)r->len;
        size_t skip = due > 4800 ? (size_t)due - 2400 : 0; // after a stall, catch up instead of lagging behind the picture
        if (due > 0) {
            n = (size_t)due - skip; if (n * 2 > cap) n = cap / 2;
            memcpy(out, r->pcm + skip * 2, n * 8); size_t used = skip + n;
            r->len -= used; r->at += (int64_t)used; memmove(r->pcm, r->pcm + used * 2, r->len * 8);
        }
    }
    ReleaseSRWLockExclusive(&r->lock);
    return n * 2;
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
    if (r->ear) { DWORD done = WaitForSingleObject(r->ear, 3000); CloseHandle(r->ear); if (done != WAIT_OBJECT_0) return; }
    if (r->heard) CloseHandle(r->heard);
    free(r->pcm); free(r->px); free(r->name); free(r);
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
