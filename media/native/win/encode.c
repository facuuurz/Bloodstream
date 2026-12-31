// H.264 and AAC through Media Foundation transforms. NVENC, AMF and Quick Sync all register as hardware
// transforms, so one path drives them. Which one to use, and whether it can be trusted, is decided in engine/trial.blood.
#include "host.h"
#include "../diag.h"
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <strmif.h>

#define STAGES 3
#define FRAMES 8
#define TIMES 128

typedef struct Pkt { struct Pkt *next; bobs_pkt info; uint8_t data[]; } Pkt;
typedef struct Queue { Pkt *head, *tail; } Queue;
typedef struct Times { int64_t hns[TIMES], ns[TIMES]; uint32_t n; } Times;
typedef struct Frame { uint8_t *nv12; int64_t pts; } Frame;

static const GUID API_CODEC = { 0x901db4c7, 0x31ce, 0x41a2, { 0x85, 0xdc, 0x8f, 0xa0, 0xbf, 0x41, 0xb8, 0xda } };
static const GUID API_RATE_MODE = { 0x1c0608e9, 0x370c, 0x4710, { 0x8a, 0x58, 0xcb, 0x61, 0x81, 0xc4, 0x24, 0x23 } };
static const GUID API_BITRATE = { 0xf7222374, 0x2144, 0x4815, { 0xb5, 0x50, 0xa3, 0x7f, 0x8e, 0x12, 0xee, 0x52 } };
static const GUID API_GOP = { 0x95f31b26, 0x95a4, 0x41aa, { 0x93, 0x03, 0x24, 0x6a, 0x7f, 0xc6, 0xee, 0xf1 } };
static const GUID API_BFRAMES = { 0x8d390aac, 0xdc5c, 0x4200, { 0xb5, 0x7f, 0x81, 0x4d, 0x04, 0xba, 0xba, 0xb2 } };
static const GUID API_FORCE_KEY = { 0x398c1b98, 0x8353, 0x475a, { 0x9e, 0xf2, 0x8f, 0x26, 0x5d, 0x26, 0x03, 0x45 } };
static const GUID API_LOW_LATENCY = { 0x9c27891a, 0xed7a, 0x40e1, { 0x88, 0xe8, 0xb2, 0x27, 0x27, 0xa0, 0x24, 0xee } };
enum { RATE_CBR = 0, PROFILE_BASE = 66, PROFILE_MAIN = 77, PROFILE_HIGH = 100 };

static struct {
    IMFTransform *mft; IMFMediaEventGenerator *events; ICodecAPI *api;
    IMFActivate *act; bool async, eos, draining, done, changed; int need;
    UINT w, h; char name[160]; int64_t frame_hns, moved, last_pts;
    uint8_t head[1024]; size_t head_n;
    Fault fault; Dump dump; Log log; bobs_venc_stats st;
    Queue out; Times times;
    // GPU side, engine thread only
    ID3D11Texture2D *y, *uv, *sy[STAGES], *suv[STAGES]; ID3D11RenderTargetView *yr, *uvr; int64_t spts[STAGES]; uint64_t put, got;
    // Frames handed from the engine to the writer
    CRITICAL_SECTION lock; HANDLE wake; Frame frame[FRAMES]; uint32_t in, take;
} V;
static struct {
    IMFTransform *mft; uint8_t asc[64]; size_t asc_n; Queue out; Times times; CRITICAL_SECTION lock; bool eos, done;
} A;
static bool g_locks;

static void locks(void) { if (!g_locks) { InitializeCriticalSection(&V.lock); InitializeCriticalSection(&A.lock); V.wake = CreateEventW(NULL, FALSE, FALSE, NULL); g_locks = true; } }
static void push(Queue *q, Pkt *p) { p->next = NULL; if (q->tail) q->tail->next = p; else q->head = p; q->tail = p; }
static Pkt *pop(Queue *q) { Pkt *p = q->head; if (p) { q->head = p->next; if (!q->head) q->tail = NULL; } return p; }
static void remember(Times *t, int64_t ns) { uint32_t i = t->n++ % TIMES; t->hns[i] = ns / 100; t->ns[i] = ns; }
static int64_t recall(const Times *t, int64_t hns) { // encoders may round by one tick
    for (uint32_t i = 0; i < TIMES && i < t->n; i++) { uint32_t k = (t->n - 1 - i) % TIMES; int64_t d = t->hns[k] - hns; if (d >= -1 && d <= 1) return t->ns[k]; }
    return hns * 100;
}

// How long an encoder that was told to finish may stay silent.
#define PATIENCE 3000000000LL
static void note_hr(const char *what, HRESULT hr) {
    char b[48]; snprintf(b, sizeof b, "%s 0x%08lX", what, (unsigned long)hr);
    EnterCriticalSection(&V.lock); bool fresh = log_add(&V.log, b); LeaveCriticalSection(&V.lock);
    if (fresh) trace("encoder %s: %s", V.name, b);
}
static void note(const char *what) {
    EnterCriticalSection(&V.lock); bool fresh = log_add(&V.log, what); LeaveCriticalSection(&V.lock);
    if (fresh) trace("encoder %s: %s", V.name, what);
}
static bool faulty(int kind) { return V.fault.kind == kind && (!V.fault.late || V.st.fed >= FAULT_LATE); }

typedef struct Enc { IMFActivate *act; bool hw, bad; } Enc;
static UINT32 find(Enc *e, UINT32 cap) {
    MFT_REGISTER_TYPE_INFO out = { MFMediaType_Video, MFVideoFormat_H264 }; UINT32 n = 0;
    const UINT32 flags[2] = { MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_ASYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER };
    if (!mf_ready()) return 0;
    for (int k = 0; k < 2; k++) {
        IMFActivate **a = NULL; UINT32 c = 0;
        if (FAILED(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, flags[k], NULL, &out, &a, &c))) continue;
        for (UINT32 i = 0; i < c; i++) if (n < cap) e[n++] = (Enc){ a[i], k == 0 }; else RELEASE(a[i]);
        CoTaskMemFree(a);
    }
    if (fault_extra() && n && n < cap) { memmove(e + 1, e, n * sizeof *e); e[0] = (Enc){ e[n].act, true, true }; IUnknown_AddRef((IUnknown *)e[0].act); n++; }
    return n;
}
static void enc_name(IMFActivate *a, char *out, size_t cap) {
    WCHAR *s = NULL; UINT32 l = 0; out[0] = 0;
    if (SUCCEEDED(IMFActivate_GetAllocatedString(a, &MFT_FRIENDLY_NAME_Attribute, &s, &l))) { put_utf8(s, out, cap); CoTaskMemFree(s); }
}
void list_encoders(Text *t) {
    Enc e[16]; UINT32 n = find(e, 16); char name[160];
    for (UINT32 i = 0; i < n; i++) { enc_name(e[i].act, name, sizeof name); if (e[i].bad) snprintf(name, sizeof name, FAULT_NAME); text_add(t, "%s\t%s\n", e[i].hw ? "hardware" : "software", name); RELEASE(e[i].act); }
}

static void set_u32(const GUID *key, UINT32 v) { if (V.api) { VARIANT x; VariantInit(&x); x.vt = VT_UI4; x.ulVal = v; ICodecAPI_SetValue(V.api, key, &x); } }
static void set_bool(const GUID *key, bool v) { if (V.api) { VARIANT x; VariantInit(&x); x.vt = VT_BOOL; x.boolVal = v ? VARIANT_TRUE : VARIANT_FALSE; ICodecAPI_SetValue(V.api, key, &x); } }

static HRESULT configure(IMFActivate *act, UINT32 fn, UINT32 fd, UINT32 kbps, UINT32 gop) {
    IMFAttributes *at = NULL; IMFMediaType *out = NULL, *in = NULL; UINT32 as = 0;
    HRESULT hr = IMFActivate_ActivateObject(act, &IID_IMFTransform, (void **)&V.mft);
    if (FAILED(hr)) return hr;
    if (SUCCEEDED(IMFTransform_GetAttributes(V.mft, &at))) {
        IMFAttributes_GetUINT32(at, &MF_TRANSFORM_ASYNC, &as);
        if (as) IMFAttributes_SetUINT32(at, &MF_TRANSFORM_ASYNC_UNLOCK, TRUE);
        IMFAttributes_SetUINT32(at, &MF_LOW_LATENCY, TRUE);
        RELEASE(at);
    }
    V.async = as != 0;
    IMFTransform_QueryInterface(V.mft, &API_CODEC, (void **)&V.api);
    set_u32(&API_RATE_MODE, RATE_CBR);
    set_u32(&API_BITRATE, kbps * 1000);
    set_u32(&API_GOP, gop);
    set_u32(&API_BFRAMES, 0);
    set_bool(&API_LOW_LATENCY, true);
    MFCreateMediaType(&out);
    IMFMediaType_SetGUID(out, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(out, &MF_MT_SUBTYPE, &MFVideoFormat_H264);
    IMFMediaType_SetUINT32(out, &MF_MT_AVG_BITRATE, kbps * 1000); IMFMediaType_SetUINT32(out, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    IMFMediaType_SetUINT64(out, &MF_MT_FRAME_SIZE, (UINT64)V.w << 32 | V.h); IMFMediaType_SetUINT64(out, &MF_MT_FRAME_RATE, (UINT64)fn << 32 | fd);
    IMFMediaType_SetUINT64(out, &MF_MT_PIXEL_ASPECT_RATIO, 1ull << 32 | 1);
    IMFMediaType_SetUINT32(out, &MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235); IMFMediaType_SetUINT32(out, &MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    IMFMediaType_SetUINT32(out, &MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709); IMFMediaType_SetUINT32(out, &MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
    const UINT32 profiles[] = { PROFILE_HIGH, PROFILE_MAIN, PROFILE_BASE }; hr = E_FAIL;
    for (int i = 0; i < 3 && FAILED(hr); i++) { IMFMediaType_SetUINT32(out, &MF_MT_MPEG2_PROFILE, profiles[i]); hr = IMFTransform_SetOutputType(V.mft, 0, out, 0); }
    if (SUCCEEDED(hr)) {
        MFCreateMediaType(&in); IMFMediaType_CopyAllItems(out, (IMFAttributes *)in);
        IMFMediaType_SetGUID(in, &MF_MT_SUBTYPE, &MFVideoFormat_NV12); IMFMediaType_DeleteItem(in, &MF_MT_AVG_BITRATE); IMFMediaType_DeleteItem(in, &MF_MT_MPEG2_PROFILE);
        IMFMediaType_SetUINT32(in, &MF_MT_DEFAULT_STRIDE, V.w); IMFMediaType_SetUINT32(in, &MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        hr = IMFTransform_SetInputType(V.mft, 0, in, 0);
    }
    if (SUCCEEDED(hr) && V.async) hr = IMFTransform_QueryInterface(V.mft, &IID_IMFMediaEventGenerator, (void **)&V.events);
    if (SUCCEEDED(hr)) hr = IMFTransform_ProcessMessage(V.mft, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    if (SUCCEEDED(hr)) hr = IMFTransform_ProcessMessage(V.mft, MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    RELEASE(in); RELEASE(out);
    return hr;
}
static void drop_mft(void) {
    RELEASE(V.events); RELEASE(V.api); if (V.mft) IMFTransform_ProcessMessage(V.mft, MFT_MESSAGE_NOTIFY_END_STREAMING, 0); RELEASE(V.mft);
    if (V.act) IMFActivate_ShutdownObject(V.act); // hardware encoders have few sessions to give
    RELEASE(V.act);
}

void encode_release_gpu(void) {
    RELEASE(V.yr); RELEASE(V.uvr); RELEASE(V.y); RELEASE(V.uv);
    for (int i = 0; i < STAGES; i++) { RELEASE(V.sy[i]); RELEASE(V.suv[i]); }
}
static bool plane(UINT w, UINT h, DXGI_FORMAT f, ID3D11Texture2D **t, ID3D11RenderTargetView **r, ID3D11Texture2D *stage[STAGES]) {
    D3D11_TEXTURE2D_DESC d = { .Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .Format = f, .SampleDesc = { 1, 0 }, .BindFlags = D3D11_BIND_RENDER_TARGET };
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &d, NULL, t)) || FAILED(ID3D11Device_CreateRenderTargetView(G.dev, (ID3D11Resource *)*t, NULL, r))) return false;
    d.BindFlags = 0; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    for (int i = 0; i < STAGES; i++) if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &d, NULL, &stage[i]))) return false;
    return true;
}

static HRESULT fetch(IMFTransform *m, Queue *q, const Times *times, bool video);
static IMFSample *sample(const void *data, DWORD n, int64_t hns, int64_t dur, DWORD align);

int32_t bobs_venc_open(int32_t encoder, uint32_t w, uint32_t h, uint32_t fn, uint32_t fd, uint32_t kbps, uint32_t gop) {
    locks();
    if (V.mft) return fail(-1, "the video encoder is already running");
    if (!G.dev) return fail(-1, "the graphics device is closed");
    w &= ~1u; h &= ~1u; encode_release_gpu();
    Enc e[16]; UINT32 n = find(e, 16), k = encoder > 0 ? (UINT32)encoder : 0;
    V.w = w; V.h = h; V.frame_hns = fn ? 10000000LL * fd / fn : 333333; V.eos = V.draining = V.done = V.changed = false; V.need = 0; V.head_n = 0; V.put = V.got = 0; V.in = V.take = 0; V.times.n = 0;
    V.last_pts = INT64_MIN; V.name[0] = 0; memset(&V.log, 0, sizeof V.log); memset(&V.st, 0, sizeof V.st); memset(&V.fault, 0, sizeof V.fault);
    HRESULT hr = MF_E_NOT_FOUND;
    if (k < n) {
        enc_name(e[k].act, V.name, sizeof V.name);
        if (e[k].bad) snprintf(V.name, sizeof V.name, FAULT_NAME);
        if (e[k].bad || fault_read().all) V.fault = fault_read();
        V.act = e[k].act; IUnknown_AddRef((IUnknown *)V.act);
        hr = configure(V.act, fn, fd, kbps, gop);
        if (FAILED(hr)) drop_mft();
    }
    for (UINT32 i = 0; i < n; i++) RELEASE(e[i].act);
    if (!n) return fail(-1, "Windows has no H.264 encoder. The N editions need the Media Feature Pack");
    if (!V.mft) return fail_hr("Opening it", hr);
    bool ok = plane(w, h, DXGI_FORMAT_R8_UNORM, &V.y, &V.yr, V.sy) && plane(w / 2, h / 2, DXGI_FORMAT_R8G8_UNORM, &V.uv, &V.uvr, V.suv);
    for (int i = 0; i < FRAMES; i++) { free(V.frame[i].nv12); V.frame[i].nv12 = malloc((size_t)w * h * 3 / 2); ok = ok && V.frame[i].nv12; }
    if (!ok) { drop_mft(); encode_release_gpu(); return fail(-1, "not enough memory for the encoder"); }
    dump_open(&V.dump, V.name, w, h);
    V.moved = bobs_now();
    return 0;
}

static bool copy_plane(uint8_t *dst, ID3D11Texture2D *src, UINT bytes, UINT rows) {
    D3D11_MAPPED_SUBRESOURCE m;
    HRESULT hr = ID3D11DeviceContext_Map(G.ctx, (ID3D11Resource *)src, 0, D3D11_MAP_READ, 0, &m);
    if (FAILED(hr)) { note_hr("Reading the picture from the GPU", hr); return false; }
    for (UINT y = 0; y < rows; y++) memcpy(dst + (size_t)y * bytes, (uint8_t *)m.pData + (size_t)y * m.RowPitch, bytes);
    ID3D11DeviceContext_Unmap(G.ctx, (ID3D11Resource *)src, 0);
    return true;
}
static void hand_over(void) { // oldest staged frame to the writer; submit() already made room
    uint32_t i = (uint32_t)(V.got % STAGES); Frame *f = &V.frame[V.in % FRAMES];
    bool ok = copy_plane(f->nv12, V.sy[i], V.w, V.h) && copy_plane(f->nv12 + (size_t)V.w * V.h, V.suv[i], V.w, V.h / 2);
    f->pts = V.spts[i]; V.got++;
    if (!ok) { V.st.lost++; return; } // better no picture than an old one
    EnterCriticalSection(&V.lock); V.in++; LeaveCriticalSection(&V.lock);
    SetEvent(V.wake);
}
int32_t bobs_venc_submit(int64_t pts) {
    ID3D11ShaderResourceView *c = canvas_srv(0); UINT cw, ch; canvas_size(&cw, &ch);
    if (!V.mft || !c) return fail(-1, "the encoder is not running");
    EnterCriticalSection(&V.lock); uint32_t queued = V.in - V.take; LeaveCriticalSection(&V.lock);
    V.st.in++;
    if (queued + (uint32_t)(V.put - V.got) >= FRAMES) return 1;
    if (V.put - V.got >= STAGES) hand_over();
    uint32_t i = (uint32_t)(V.put % STAGES); float sx = (float)cw / V.w, sy = (float)ch / V.h;
    draw_plane(V.yr, V.w, V.h, c, 1, sx, sy);
    draw_plane(V.uvr, V.w / 2, V.h / 2, c, 2, sx * 2, sy * 2);
    ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)V.sy[i], (ID3D11Resource *)V.y);
    ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)V.suv[i], (ID3D11Resource *)V.uv);
    ID3D11DeviceContext_Flush(G.ctx);
    V.spts[i] = pts; V.put++;
    if (V.put - V.got >= 2) hand_over();
    return 0;
}
static volatile LONG g_force_key;
void bobs_venc_key(void) { InterlockedExchange(&g_force_key, 1); }
void bobs_venc_eos(void) {
    if (!V.mft) return;
    for (int64_t end = bobs_now() + PATIENCE; V.got < V.put;) {
        if (bobs_now() > end) { V.st.lost += V.put - V.got; V.got = V.put; break; } // the encoder hangs
        EnterCriticalSection(&V.lock); bool full = V.in - V.take >= FRAMES; LeaveCriticalSection(&V.lock);
        if (full) Sleep(1); else hand_over();
    }
    EnterCriticalSection(&V.lock); V.eos = true; LeaveCriticalSection(&V.lock);
    SetEvent(V.wake);
}

static void keep_header(IMFTransform *m) { // what the encoder says about its stream; mux.Assembler trusts the stream itself first
    IMFMediaType *t = NULL; UINT32 n = 0; uint8_t b[sizeof V.head];
    if (V.head_n) return;
    if (SUCCEEDED(IMFTransform_GetOutputCurrentType(m, 0, &t)) && SUCCEEDED(IMFMediaType_GetBlob(t, &MF_MT_MPEG_SEQUENCE_HEADER, b, sizeof b, &n)) && n) { memcpy(V.head, b, n); V.head_n = n; dump_header(&V.dump, b, n); }
    RELEASE(t);
}
// Hardware encoders announce their final output type with a format change; so do drivers that change their mind.
static HRESULT accept_change(IMFTransform *m) {
    HRESULT hr = MF_E_INVALIDMEDIATYPE; IMFMediaType *t = NULL;
    for (DWORD i = 0; FAILED(hr) && SUCCEEDED(IMFTransform_GetOutputAvailableType(m, 0, i, &t)); i++) {
        GUID g = { 0 }; UINT64 size = 0;
        if (SUCCEEDED(IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &g)) && IsEqualGUID(&g, &MFVideoFormat_H264)) {
            hr = IMFTransform_SetOutputType(m, 0, t, 0);
            if (FAILED(hr)) note_hr("Accepting the new output format", hr);
            else if (SUCCEEDED(IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &size)) && size != ((UINT64)V.w << 32 | V.h)) { char b[48]; snprintf(b, sizeof b, "Size changed to %ux%u", (unsigned)(size >> 32), (unsigned)size); note(b); }
        }
        RELEASE(t);
    }
    V.st.changes++; V.changed = true; V.head_n = 0;
    trace("encoder %s: output format changed, 0x%08lX", V.name, (unsigned long)hr);
    return V.st.changes > 100 ? MF_E_INVALIDMEDIATYPE : hr;
}
static void keep_packet(uint8_t *p, DWORD n, int64_t ns, bool marked) {
    dump_packet(&V.dump, p, n, ns, marked);
    if (faulty(FAULT_SILENT)) return;
    if (faulty(FAULT_NOKEY)) marked = false;
    if (faulty(FAULT_BARE)) n = (DWORD)nal_strip(p, n);
    Pkt *k = n ? malloc(sizeof *k + n) : NULL;
    if (!k) return;
    k->info = (bobs_pkt){ ns, ns, n, (marked ? 1u : 0u) | (V.changed ? 2u : 0u) }; memcpy(k->data, p, n);
    V.changed = false; V.st.out++; V.st.marked += marked;
    if (ns < V.last_pts) V.st.reordered++;
    V.last_pts = ns;
    push(&V.out, k);
}
// One ProcessOutput call. Queues a packet, or takes over a new output format, and says whether to go on.
static HRESULT fetch(IMFTransform *m, Queue *q, const Times *times, bool video) {
    MFT_OUTPUT_STREAM_INFO si; MFT_OUTPUT_DATA_BUFFER o; IMFSample *own = NULL; IMFMediaBuffer *b = NULL; DWORD st = 0;
    memset(&o, 0, sizeof o); memset(&si, 0, sizeof si); IMFTransform_GetOutputStreamInfo(m, 0, &si);
    if (!(si.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))) {
        MFCreateSample(&own); MFCreateMemoryBuffer(max(si.cbSize, 8192u), &b); IMFSample_AddBuffer(own, b); RELEASE(b); o.pSample = own;
    }
    HRESULT hr = IMFTransform_ProcessOutput(m, 0, 1, &o, &st);
    if (hr == MF_E_TRANSFORM_STREAM_CHANGE && video) hr = accept_change(m);
    else if (SUCCEEDED(hr) && o.pSample) {
        BYTE *p = NULL; DWORD n = 0; LONGLONG ts = 0; UINT32 key = 0;
        if (video) keep_header(m);
        IMFSample_GetSampleTime(o.pSample, &ts); IMFSample_GetUINT32(o.pSample, &MFSampleExtension_CleanPoint, &key);
        HRESULT got = IMFSample_ConvertToContiguousBuffer(o.pSample, &b);
        if (SUCCEEDED(got)) got = IMFMediaBuffer_Lock(b, &p, NULL, &n);
        if (SUCCEEDED(got)) {
            int64_t ns = recall(times, ts);
            if (video) { if (n) keep_packet(p, n, ns, key != 0); }
            else { Pkt *k = n ? malloc(sizeof *k + n) : NULL; if (k) { k->info = (bobs_pkt){ ns, ns, n, 1 }; memcpy(k->data, p, n); push(q, k); } }
            IMFMediaBuffer_Unlock(b);
        } else if (video) note_hr("Reading a packet", got);
    } else if (FAILED(hr) && video && hr != MF_E_TRANSFORM_NEED_MORE_INPUT) note_hr("ProcessOutput", hr);
    if (o.pSample && o.pSample != own) RELEASE(o.pSample);
    if (o.pEvents) RELEASE(o.pEvents);
    RELEASE(b); RELEASE(own);
    return hr;
}
static IMFSample *sample(const void *data, DWORD n, int64_t hns, int64_t dur, DWORD align) {
    IMFSample *s = NULL; IMFMediaBuffer *b = NULL; BYTE *p = NULL;
    if (SUCCEEDED(MFCreateSample(&s)) && SUCCEEDED(MFCreateAlignedMemoryBuffer(n, align > 64 ? align - 1 : MF_64_BYTE_ALIGNMENT, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &p, NULL, NULL))) {
        memcpy(p, data, n); IMFMediaBuffer_Unlock(b); IMFMediaBuffer_SetCurrentLength(b, n); IMFSample_AddBuffer(s, b);
        IMFSample_SetSampleTime(s, hns); IMFSample_SetSampleDuration(s, dur);
    }
    else RELEASE(s);
    RELEASE(b);
    return s;
}
static bool feed(void) { // next queued frame into the encoder
    EnterCriticalSection(&V.lock); bool have = V.take != V.in; LeaveCriticalSection(&V.lock);
    if (!have) return false;
    Frame *f = &V.frame[V.take % FRAMES]; MFT_INPUT_STREAM_INFO si = { 0 }; IMFTransform_GetInputStreamInfo(V.mft, 0, &si);
    if (faulty(FAULT_BLACK)) { memset(f->nv12, 16, (size_t)V.w * V.h); memset(f->nv12 + (size_t)V.w * V.h, 128, (size_t)V.w * V.h / 2); }
    IMFSample *s = sample(f->nv12, V.w * V.h * 3 / 2, f->pts / 100, V.frame_hns, si.cbAlignment);
    remember(&V.times, f->pts);
    bool want_key = InterlockedExchange(&g_force_key, 0) != 0;
    if (want_key && !faulty(FAULT_NOKEY)) set_u32(&API_FORCE_KEY, 1);
    HRESULT hr = s ? IMFTransform_ProcessInput(V.mft, 0, s, 0) : E_OUTOFMEMORY;
    if (hr == MF_E_NOTACCEPTING) { while (SUCCEEDED(fetch(V.mft, &V.out, &V.times, true))) {} hr = IMFTransform_ProcessInput(V.mft, 0, s, 0); } // it had pictures to give first
    if (SUCCEEDED(hr)) V.st.fed++;
    else { V.st.rejected++; note_hr("ProcessInput", hr); if (want_key) InterlockedExchange(&g_force_key, 1); }
    RELEASE(s);
    EnterCriticalSection(&V.lock); V.take++; LeaveCriticalSection(&V.lock);
    return true;
}
static bool ended(void) { EnterCriticalSection(&V.lock); bool e = V.eos && V.take == V.in; LeaveCriticalSection(&V.lock); return e; }

static bool step(void) { // returns whether anything moved
    bool moved = false;
    if (V.async) {
        IMFMediaEvent *ev = NULL;
        while (SUCCEEDED(IMFMediaEventGenerator_GetEvent(V.events, MF_EVENT_FLAG_NO_WAIT, &ev))) {
            MediaEventType t = MEUnknown; IMFMediaEvent_GetType(ev, &t); RELEASE(ev); moved = true;
            if (t == METransformNeedInput) V.need++;
            else if (t == METransformHaveOutput) fetch(V.mft, &V.out, &V.times, true);
            else if (t == METransformDrainComplete) V.done = true;
        }
        while (V.need > 0 && feed()) { V.need--; moved = true; }
    } else {
        if (feed()) { moved = true; while (SUCCEEDED(fetch(V.mft, &V.out, &V.times, true))) {} }
    }
    if (!V.draining && ended()) { V.moved = bobs_now();
        V.draining = moved = true;
        IMFTransform_ProcessMessage(V.mft, MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0); IMFTransform_ProcessMessage(V.mft, MFT_MESSAGE_COMMAND_DRAIN, 0);
        if (!V.async) { while (SUCCEEDED(fetch(V.mft, &V.out, &V.times, true))) {} V.done = true; }
    }
    return moved;
}
static int32_t give(Queue *q, uint8_t *out, size_t cap, bobs_pkt *pkt) {
    *pkt = q->head->info;
    if (pkt->size > cap) return -7;
    Pkt *p = pop(q); memcpy(out, p->data, p->info.size); free(p);
    return 1;
}
int32_t bobs_venc_take(uint8_t *out, size_t cap, bobs_pkt *pkt, uint32_t wait_ms) {
    if (!V.mft) return 2;
    for (int64_t end = bobs_now() + (int64_t)wait_ms * 1000000;;) {
        if (V.out.head) return give(&V.out, out, cap, pkt);
        if (V.done) return 2;
        if (step()) { V.moved = bobs_now(); continue; }
        if (V.eos && bobs_now() - V.moved > PATIENCE) { note("It never finished"); V.done = true; return 2; }
        int64_t left = end - bobs_now();
        if (left <= 0) return 0;
        WaitForSingleObject(V.wake, V.async ? 1 : (DWORD)(left / 1000000 + 1));
    }
}
size_t bobs_venc_header(uint8_t *out, size_t cap) {
    if (faulty(FAULT_HEADER)) return copy_out((const char *)OTHER_HEADER, sizeof OTHER_HEADER, out, cap);
    return copy_out((const char *)V.head, V.head_n, out, cap);
}
void bobs_venc_stats_read(bobs_venc_stats *out) { *out = V.st; }
size_t bobs_venc_log(uint8_t *out, size_t cap) {
    locks(); EnterCriticalSection(&V.lock); size_t n = copy_out(V.log.text, strlen(V.log.text), out, cap); LeaveCriticalSection(&V.lock);
    return n;
}
size_t bobs_venc_name(uint8_t *out, size_t cap) { return copy_out(V.name, strlen(V.name), out, cap); }

int32_t bobs_aenc_open(uint32_t kbps) {
    locks();
    if (A.mft) return fail(-1, "the audio encoder is already running");
    if (!mf_ready()) return -1;
    MFT_REGISTER_TYPE_INFO in_t = { MFMediaType_Audio, MFAudioFormat_PCM }, out_t = { MFMediaType_Audio, MFAudioFormat_AAC }; IMFActivate **a = NULL; UINT32 n = 0;
    HRESULT hr = MFTEnumEx(MFT_CATEGORY_AUDIO_ENCODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER, &in_t, &out_t, &a, &n);
    if (SUCCEEDED(hr)) hr = n ? IMFActivate_ActivateObject(a[0], &IID_IMFTransform, (void **)&A.mft) : MF_E_NOT_FOUND;
    for (UINT32 i = 0; i < n; i++) RELEASE(a[i]);
    CoTaskMemFree(a);
    UINT32 bytes = kbps >= 192 ? 24000 : kbps >= 160 ? 20000 : kbps >= 128 ? 16000 : 12000; IMFMediaType *t[2] = { NULL, NULL };
    for (int i = 0; SUCCEEDED(hr) && i < 2; i++) { // input PCM16, then output AAC-LC
        MFCreateMediaType(&t[i]);
        IMFMediaType_SetGUID(t[i], &MF_MT_MAJOR_TYPE, &MFMediaType_Audio); IMFMediaType_SetGUID(t[i], &MF_MT_SUBTYPE, i ? &MFAudioFormat_AAC : &MFAudioFormat_PCM);
        IMFMediaType_SetUINT32(t[i], &MF_MT_AUDIO_BITS_PER_SAMPLE, 16); IMFMediaType_SetUINT32(t[i], &MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); IMFMediaType_SetUINT32(t[i], &MF_MT_AUDIO_NUM_CHANNELS, 2);
        if (i) { IMFMediaType_SetUINT32(t[i], &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, bytes); IMFMediaType_SetUINT32(t[i], &MF_MT_AAC_PAYLOAD_TYPE, 0); IMFMediaType_SetUINT32(t[i], &MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29); hr = IMFTransform_SetOutputType(A.mft, 0, t[i], 0); }
        else { IMFMediaType_SetUINT32(t[i], &MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); IMFMediaType_SetUINT32(t[i], &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 192000); IMFMediaType_SetUINT32(t[i], &MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE); hr = IMFTransform_SetInputType(A.mft, 0, t[i], 0); }
    }
    if (SUCCEEDED(hr)) { // MF_MT_USER_DATA is 12 bytes of HEAACWAVEINFO followed by the AudioSpecificConfig
        IMFMediaType *o = NULL; uint8_t blob[128]; UINT32 bn = 0; A.asc_n = 0;
        if (SUCCEEDED(IMFTransform_GetOutputCurrentType(A.mft, 0, &o)) && SUCCEEDED(IMFMediaType_GetBlob(o, &MF_MT_USER_DATA, blob, sizeof blob, &bn)) && bn > 12) { A.asc_n = min(bn - 12, sizeof A.asc); memcpy(A.asc, blob + 12, A.asc_n); }
        if (A.asc_n < 2) { A.asc[0] = 0x11; A.asc[1] = 0x90; A.asc_n = 2; } // AAC-LC, 48 kHz, stereo
        RELEASE(o);
        hr = IMFTransform_ProcessMessage(A.mft, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    }
    RELEASE(t[0]); RELEASE(t[1]);
    A.eos = A.done = false; A.times.n = 0;
    if (FAILED(hr)) { RELEASE(A.mft); return fail_hr("The AAC encoder", hr); }
    return 0;
}
int32_t bobs_aenc_push(const float *pcm, size_t floats, int64_t pts) {
    int16_t s16[4096]; size_t n = min(floats, (size_t)4096);
    if (!A.mft) return -1;
    for (size_t i = 0; i < n; i++) { float x = pcm[i] * 32767.0f; s16[i] = (int16_t)(x > 32767.0f ? 32767.0f : x < -32768.0f ? -32768.0f : x + (x < 0 ? -0.5f : 0.5f)); }
    IMFSample *s = sample(s16, (DWORD)(n * 2), pts / 100, (int64_t)(n / 2) * 10000000 / 48000, 0);
    EnterCriticalSection(&A.lock);
    remember(&A.times, pts);
    HRESULT hr = s ? IMFTransform_ProcessInput(A.mft, 0, s, 0) : E_OUTOFMEMORY;
    while (SUCCEEDED(hr) && SUCCEEDED(fetch(A.mft, &A.out, &A.times, false))) {}
    LeaveCriticalSection(&A.lock);
    RELEASE(s);
    return SUCCEEDED(hr) ? 0 : fail_hr("AAC encoding", hr);
}
void bobs_aenc_eos(void) {
    if (!A.mft) return;
    EnterCriticalSection(&A.lock);
    IMFTransform_ProcessMessage(A.mft, MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0); IMFTransform_ProcessMessage(A.mft, MFT_MESSAGE_COMMAND_DRAIN, 0);
    while (SUCCEEDED(fetch(A.mft, &A.out, &A.times, false))) {}
    A.done = true;
    LeaveCriticalSection(&A.lock);
}
int32_t bobs_aenc_take(uint8_t *out, size_t cap, bobs_pkt *pkt) {
    if (!A.mft) return 2;
    EnterCriticalSection(&A.lock);
    int32_t r = A.out.head ? give(&A.out, out, cap, pkt) : A.done ? 2 : 0;
    LeaveCriticalSection(&A.lock);
    return r;
}
size_t bobs_aenc_header(uint8_t *out, size_t cap) { return copy_out((const char *)A.asc, A.asc_n, out, cap); }
void bobs_enc_close(void) {
    drop_mft(); dump_close(&V.dump);
    for (Pkt *p; (p = pop(&V.out));) free(p);
    for (int i = 0; i < FRAMES; i++) { free(V.frame[i].nv12); V.frame[i].nv12 = NULL; }
    if (A.mft) IMFTransform_ProcessMessage(A.mft, MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
    RELEASE(A.mft);
    for (Pkt *p; (p = pop(&A.out));) free(p);
}
