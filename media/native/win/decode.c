// H.264 back to pictures with the decoder of Windows, to judge what an encoder made and whether a recording plays.
#include "host.h"
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mftransform.h>

typedef struct Pic { struct Pic *next; int64_t pts; bool other; uint8_t px[]; } Pic;
static struct { IMFTransform *m; IMFActivate *act; UINT w, h, fw, fh; LONG stride; Pic *head, *tail; } D; // engine thread

// Takes the decoder's NV12 output type and remembers how its pictures are laid out.
static HRESULT choose(void) {
    IMFMediaType *t = NULL; HRESULT hr = MF_E_INVALIDMEDIATYPE;
    for (DWORD i = 0; FAILED(hr) && SUCCEEDED(IMFTransform_GetOutputAvailableType(D.m, 0, i, &t)); i++) {
        GUID g = { 0 }; UINT64 size = 0; UINT32 stride = 0;
        if (SUCCEEDED(IMFMediaType_GetGUID(t, &MF_MT_SUBTYPE, &g)) && IsEqualGUID(&g, &MFVideoFormat_NV12)) {
            hr = IMFTransform_SetOutputType(D.m, 0, t, 0);
            if (SUCCEEDED(IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &size))) { D.fw = (UINT)(size >> 32); D.fh = (UINT)size; }
            D.stride = SUCCEEDED(IMFMediaType_GetUINT32(t, &MF_MT_DEFAULT_STRIDE, &stride)) && (LONG)stride > 0 ? (LONG)stride : (LONG)D.fw;
        }
        RELEASE(t);
    }
    return hr;
}
void bobs_vdec_close(void) {
    if (D.m) IMFTransform_ProcessMessage(D.m, MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
    RELEASE(D.m);
    if (D.act) IMFActivate_ShutdownObject(D.act);
    RELEASE(D.act);
    while (D.head) { Pic *p = D.head; D.head = p->next; free(p); }
    memset(&D, 0, sizeof D);
}
int32_t bobs_vdec_open(uint32_t w, uint32_t h) {
    MFT_REGISTER_TYPE_INFO in = { MFMediaType_Video, MFVideoFormat_H264 }; IMFActivate **a = NULL; UINT32 n = 0; IMFMediaType *t = NULL; IMFAttributes *at = NULL;
    bobs_vdec_close();
    if (!mf_ready()) return -1;
    HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER, &in, NULL, &a, &n);
    if (SUCCEEDED(hr)) hr = n ? IMFActivate_ActivateObject(a[0], &IID_IMFTransform, (void **)&D.m) : MF_E_NOT_FOUND;
    if (SUCCEEDED(hr)) { D.act = a[0]; IUnknown_AddRef((IUnknown *)D.act); }
    for (UINT32 i = 0; i < n; i++) RELEASE(a[i]);
    CoTaskMemFree(a);
    D.w = w & ~1u; D.h = h & ~1u;
    if (SUCCEEDED(hr) && SUCCEEDED(IMFTransform_GetAttributes(D.m, &at))) { IMFAttributes_SetUINT32(at, &MF_LOW_LATENCY, TRUE); RELEASE(at); }
    if (SUCCEEDED(hr)) {
        MFCreateMediaType(&t);
        IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFVideoFormat_H264);
        IMFMediaType_SetUINT64(t, &MF_MT_FRAME_SIZE, (UINT64)D.w << 32 | D.h); IMFMediaType_SetUINT32(t, &MF_MT_INTERLACE_MODE, MFVideoInterlace_MixedInterlaceOrProgressive);
        hr = IMFTransform_SetInputType(D.m, 0, t, 0);
        RELEASE(t);
    }
    if (SUCCEEDED(hr)) hr = choose();
    if (SUCCEEDED(hr)) hr = IMFTransform_ProcessMessage(D.m, MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    if (FAILED(hr)) { bobs_vdec_close(); return fail_hr("The H.264 decoder", hr); }
    return 0;
}
static HRESULT pull(void) { // one picture out of the decoder
    MFT_OUTPUT_STREAM_INFO si = { 0 }; MFT_OUTPUT_DATA_BUFFER o; IMFMediaBuffer *b = NULL; IMFSample *own = NULL; DWORD st = 0;
    memset(&o, 0, sizeof o); IMFTransform_GetOutputStreamInfo(D.m, 0, &si);
    if (!(si.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))) { MFCreateSample(&own); MFCreateMemoryBuffer(max(si.cbSize, 8192u), &b); IMFSample_AddBuffer(own, b); RELEASE(b); o.pSample = own; }
    HRESULT hr = IMFTransform_ProcessOutput(D.m, 0, 1, &o, &st);
    if (hr == MF_E_TRANSFORM_STREAM_CHANGE) hr = choose();
    else if (SUCCEEDED(hr) && o.pSample) {
        BYTE *p = NULL; DWORD n = 0; LONGLONG ts = 0; IMFSample_GetSampleTime(o.pSample, &ts);
        if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(o.pSample, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &p, NULL, &n))) {
            Pic *k = calloc(1, sizeof *k + (size_t)D.w * D.h * 3 / 2);
            if (k) {
                // Heights are padded to 16 rows, so a 1080p picture comes in 1088.
                k->pts = ts * 100; k->other = D.fw < D.w || D.fh < D.h || D.fw >= D.w + 16 || D.fh >= D.h + 16 || n < (size_t)D.stride * D.fh * 3 / 2;
                if (!k->other) {
                    for (UINT y = 0; y < D.h; y++) memcpy(k->px + (size_t)y * D.w, p + (size_t)y * (size_t)D.stride, D.w);
                    for (UINT y = 0; y < D.h / 2; y++) memcpy(k->px + (size_t)(D.h + y) * D.w, p + (size_t)(D.fh + y) * (size_t)D.stride, D.w);
                }
                if (D.tail) D.tail->next = k; else D.head = k;
                D.tail = k;
            }
            IMFMediaBuffer_Unlock(b);
        }
    }
    if (o.pSample && o.pSample != own) RELEASE(o.pSample);
    if (o.pEvents) RELEASE(o.pEvents);
    RELEASE(b); RELEASE(own);
    return hr;
}
int32_t bobs_vdec_push(const uint8_t *data, size_t n, int64_t pts) {
    IMFSample *s = NULL; IMFMediaBuffer *b = NULL; BYTE *p = NULL; HRESULT hr = S_OK;
    if (!D.m) return fail(-1, "the decoder is not running");
    if (n) {
        if (SUCCEEDED(hr = MFCreateSample(&s)) && SUCCEEDED(hr = MFCreateMemoryBuffer((DWORD)n, &b)) && SUCCEEDED(hr = IMFMediaBuffer_Lock(b, &p, NULL, NULL))) {
            memcpy(p, data, n); IMFMediaBuffer_Unlock(b); IMFMediaBuffer_SetCurrentLength(b, (DWORD)n); IMFSample_AddBuffer(s, b); IMFSample_SetSampleTime(s, pts / 100);
            hr = IMFTransform_ProcessInput(D.m, 0, s, 0);
            if (hr == MF_E_NOTACCEPTING) { for (int i = 0; i < 64 && SUCCEEDED(pull()); i++) {} hr = IMFTransform_ProcessInput(D.m, 0, s, 0); }
        }
        RELEASE(b); RELEASE(s);
    } else { IMFTransform_ProcessMessage(D.m, MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0); IMFTransform_ProcessMessage(D.m, MFT_MESSAGE_COMMAND_DRAIN, 0); }
    for (int i = 0; i < 64 && SUCCEEDED(pull()); i++) {}
    return SUCCEEDED(hr) ? 0 : fail_hr("Decoding", hr);
}
int32_t bobs_vdec_take(uint8_t *out, size_t cap, int64_t *pts) {
    Pic *p = D.head; size_t need = (size_t)D.w * D.h * 3 / 2;
    if (!p) return 0;
    D.head = p->next; if (!D.head) D.tail = NULL;
    int32_t r = p->other || need > cap ? 2 : 1; *pts = p->pts;
    if (r == 1) memcpy(out, p->px, need);
    free(p);
    return r;
}

// --- a finished recording, through the same reader that Windows players use ---
static HRESULT read_some(IMFSourceReader *rd, DWORD stream, int64_t limit, bobs_check *out) { // until the end, or `limit` samples
    for (int64_t i = 0; i < limit; i++) {
        DWORD fl = 0; LONGLONG ts = 0; IMFSample *s = NULL;
        HRESULT hr = IMFSourceReader_ReadSample(rd, stream, 0, NULL, &fl, &ts, &s);
        if (SUCCEEDED(hr) && (fl & MF_SOURCE_READERF_ERROR)) hr = E_FAIL;
        if (s && stream == (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM) out->sound++;
        else if (s) {
            IMFMediaBuffer *b = NULL; BYTE *p = NULL; DWORD n = 0; uint64_t sum = 0, c = 0;
            if (SUCCEEDED(IMFSample_ConvertToContiguousBuffer(s, &b)) && SUCCEEDED(IMFMediaBuffer_Lock(b, &p, NULL, &n))) {
                for (DWORD k = 0; k < n / 3 * 2; k += 97) { sum += p[k]; c++; } // luma comes first in NV12
                IMFMediaBuffer_Unlock(b);
            }
            RELEASE(b); out->frames++; out->black += !c || sum / c < 20;
        }
        RELEASE(s);
        if (FAILED(hr)) return hr;
        if (fl & MF_SOURCE_READERF_ENDOFSTREAM) return S_OK;
    }
    return S_OK;
}
int32_t bobs_file_check(const uint8_t *path, size_t n, uint32_t all, bobs_check *out) {
    const DWORD vs = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, as = (DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    IMFSourceReader *rd = NULL; IMFMediaType *t = NULL; WCHAR *w = wide(path, n); PROPVARIANT v;
    memset(out, 0, sizeof *out);
    if (!mf_ready()) { free(w); return -2; }
    for (WCHAR *c = w; *c; c++) if (*c == L'/') *c = L'\\';
    HRESULT hr = MFCreateSourceReaderFromURL(w, NULL, &rd);
    free(w);
    if (hr == MF_E_UNSUPPORTED_BYTESTREAM_TYPE) return fail(-2, "Windows cannot open this kind of file"); // MKV on Windows Server
    if (FAILED(hr)) { out->error = hr; return fail_hr("Windows opening the recording", hr); }
    static const GUID by_time = { 0 };
    PropVariantInit(&v);
    if (SUCCEEDED(IMFSourceReader_GetPresentationAttribute(rd, (DWORD)MF_SOURCE_READER_MEDIASOURCE, &MF_PD_DURATION, &v)) && v.vt == VT_UI8) out->length = (int64_t)v.uhVal.QuadPart * 100;
    IMFSourceReader_SetStreamSelection(rd, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
    hr = IMFSourceReader_SetStreamSelection(rd, vs, TRUE);
    if (FAILED(hr)) { out->error = hr; RELEASE(rd); return fail(-1, "Windows finds no video in the recording"); }
    MFCreateMediaType(&t); IMFMediaType_SetGUID(t, &MF_MT_MAJOR_TYPE, &MFMediaType_Video); IMFMediaType_SetGUID(t, &MF_MT_SUBTYPE, &MFVideoFormat_NV12);
    hr = IMFSourceReader_SetCurrentMediaType(rd, vs, NULL, t); RELEASE(t);
    if (FAILED(hr)) { out->error = hr; RELEASE(rd); return fail_hr("Windows decoding the video", hr); }
    hr = read_some(rd, vs, all ? INT64_MAX : 60, out);
    if (SUCCEEDED(hr) && !all && out->length > 6000000000LL) {
        PropVariantInit(&v); v.vt = VT_I8; v.hVal.QuadPart = (out->length - 3000000000LL) / 100;
        if (SUCCEEDED(IMFSourceReader_SetCurrentPosition(rd, &by_time, &v))) hr = read_some(rd, vs, 600, out);
    }
    if (SUCCEEDED(IMFSourceReader_GetCurrentMediaType(rd, vs, &t))) { UINT64 size = 0; IMFMediaType_GetUINT64(t, &MF_MT_FRAME_SIZE, &size); out->w = (uint32_t)(size >> 32); out->h = (uint32_t)size; RELEASE(t); }
    if (SUCCEEDED(hr) && SUCCEEDED(IMFSourceReader_SetStreamSelection(rd, as, TRUE))) { // sound is only counted
        IMFSourceReader_SetStreamSelection(rd, vs, FALSE);
        PropVariantInit(&v); v.vt = VT_I8; IMFSourceReader_SetCurrentPosition(rd, &by_time, &v);
        read_some(rd, as, all ? INT64_MAX : 60, out);
    }
    RELEASE(rd);
    if (FAILED(hr)) { out->error = hr; return fail_hr("Windows decoding the video", hr); }
    return out->frames ? 0 : fail(-1, "the video has no pictures that Windows can show");
}
