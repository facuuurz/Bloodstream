// WASAPI microphones, desktop loopback and the monitoring output. Windows resamples to 48 kHz stereo float for us.
#include "host.h"
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

static const GUID CLSID_Enumr = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const GUID IID_Enumr = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const GUID IID_Client = { 0x1CB9AD4C, 0xDBFA, 0x4c32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
static const GUID IID_Capture = { 0xC8ADBD64, 0xE71E, 0x48a0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };
static const GUID IID_Render = { 0xF294ACFC, 0x3146, 0x4483, { 0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2 } };
static const PROPERTYKEY KEY_NAME = { { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14 };

#define MAX_AIN 16
typedef struct Ain { bool used, lost; IAudioClient *cl; IAudioCaptureClient *cap; EDataFlow flow; LPWSTR dflt; int64_t look; } Ain; // dflt: the default device it follows
static Ain g_in[MAX_AIN + 1];
static IAudioClient *g_out; static IAudioRenderClient *g_render; static UINT32 g_out_frames; static LPWSTR g_out_id; static int64_t g_out_look;

static IMMDeviceEnumerator *devices(void) {
    IMMDeviceEnumerator *e = NULL;
    com_ready();
    HRESULT hr = CoCreateInstance(&CLSID_Enumr, NULL, CLSCTX_ALL, &IID_Enumr, (void **)&e);
    if (FAILED(hr)) fail_hr("Audio device list", hr);
    return e;
}
void list_endpoints(bool speakers, Text *t) {
    IMMDeviceEnumerator *e = devices(); IMMDeviceCollection *c = NULL; UINT n = 0;
    if (e && SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(e, speakers ? eRender : eCapture, DEVICE_STATE_ACTIVE, &c)) && SUCCEEDED(IMMDeviceCollection_GetCount(c, &n)))
        for (UINT i = 0; i < n; i++) {
            IMMDevice *d = NULL; LPWSTR id = NULL; IPropertyStore *ps = NULL; PROPVARIANT v; memset(&v, 0, sizeof v);
            if (SUCCEEDED(IMMDeviceCollection_Item(c, i, &d)) && SUCCEEDED(IMMDevice_GetId(d, &id))) {
                text_addw(t, id); text_add(t, "\t");
                if (SUCCEEDED(IMMDevice_OpenPropertyStore(d, STGM_READ, &ps)) && SUCCEEDED(IPropertyStore_GetValue(ps, &KEY_NAME, &v)) && v.vt == VT_LPWSTR) text_addw(t, v.pwszVal);
                text_add(t, "\n");
            }
            PropVariantClear(&v); RELEASE(ps); CoTaskMemFree(id); RELEASE(d);
        }
    RELEASE(c); RELEASE(e);
}

static IAudioClient *open_client(EDataFlow flow, const uint8_t *id, size_t n, DWORD flags, REFERENCE_TIME buffer) {
    IMMDeviceEnumerator *e = devices(); IMMDevice *d = NULL; IAudioClient *cl = NULL; HRESULT hr = E_FAIL;
    if (!e) return NULL;
    if (n) { WCHAR *w = wide(id, n); hr = IMMDeviceEnumerator_GetDevice(e, w, &d); free(w); }
    if (FAILED(hr)) hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(e, flow, eConsole, &d);
    if (SUCCEEDED(hr)) hr = IMMDevice_Activate(d, &IID_Client, CLSCTX_ALL, NULL, (void **)&cl);
    if (SUCCEEDED(hr)) {
        WAVEFORMATEX f = { WAVE_FORMAT_IEEE_FLOAT, 2, 48000, 48000 * 8, 8, 32, 0 };
        hr = IAudioClient_Initialize(cl, AUDCLNT_SHAREMODE_SHARED, flags | 0x80000000 /* AUTOCONVERTPCM */ | 0x08000000 /* SRC_DEFAULT_QUALITY */, buffer, 0, &f, NULL);
        if (FAILED(hr)) RELEASE(cl);
    }
    RELEASE(d); RELEASE(e);
    if (!cl) {
        if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) fail(-1, flow == eCapture ? "no microphone is connected" : "no audio output is connected");
        else if (hr == E_ACCESSDENIED) fail(-1, "Windows blocked microphone access (Settings > Privacy > Microphone)");
        else fail_hr("Opening the audio device", hr);
    }
    return cl;
}

static LPWSTR default_id(EDataFlow flow) {
    IMMDeviceEnumerator *e = devices(); IMMDevice *d = NULL; LPWSTR id = NULL;
    if (e && SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(e, flow, eConsole, &d))) IMMDevice_GetId(d, &id);
    RELEASE(d); RELEASE(e);
    return id;
}
// Someone plugged in headphones or chose another device: an input set to "default" moves with it.
static bool moved(Ain *a) {
    if (!a->dflt || bobs_now() < a->look) return false;
    a->look = bobs_now() + 1000000000LL;
    LPWSTR now = default_id(a->flow); bool other = now && wcscmp(now, a->dflt);
    CoTaskMemFree(now);
    return other;
}

uint32_t bobs_ain_open(uint32_t loopback, const uint8_t *id, size_t n) {
    uint32_t h = 1;
    while (h <= MAX_AIN && g_in[h].used) h++;
    if (h > MAX_AIN) { fail(-1, "too many audio inputs"); return 0; }
    IAudioClient *cl = open_client(loopback ? eRender : eCapture, id, n, loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0, 2000000);
    IAudioCaptureClient *cap = NULL;
    if (!cl) return 0;
    HRESULT hr = IAudioClient_GetService(cl, &IID_Capture, (void **)&cap);
    if (SUCCEEDED(hr)) hr = IAudioClient_Start(cl);
    if (FAILED(hr)) { fail_hr("Starting the audio device", hr); RELEASE(cap); RELEASE(cl); return 0; }
    g_in[h] = (Ain){ true, false, cl, cap, loopback ? eRender : eCapture, n ? NULL : default_id(loopback ? eRender : eCapture), bobs_now() + 1000000000LL };
    return h;
}
// Returns floats read; SIZE_MAX once the device has disappeared.
size_t bobs_ain_read(uint32_t h, float *out, size_t cap) {
    if (!h || h > MAX_AIN || !g_in[h].used) return 0;
    Ain *a = &g_in[h]; size_t got = 0; UINT32 packet = 0;
    if (!a->lost && moved(a)) a->lost = true;
    if (a->lost) return SIZE_MAX;
    for (;;) {
        HRESULT hr = IAudioCaptureClient_GetNextPacketSize(a->cap, &packet);
        if (FAILED(hr)) { a->lost = true; return got ? got : SIZE_MAX; }
        if (!packet || got + (size_t)packet * 2 > cap) return got;
        BYTE *p = NULL; UINT32 frames = 0; DWORD fl = 0;
        if (FAILED(IAudioCaptureClient_GetBuffer(a->cap, &p, &frames, &fl, NULL, NULL))) { a->lost = true; return got ? got : SIZE_MAX; }
        size_t k = (size_t)frames * 2;
        if (fl & AUDCLNT_BUFFERFLAGS_SILENT) memset(out + got, 0, k * sizeof(float)); else memcpy(out + got, p, k * sizeof(float));
        got += k; IAudioCaptureClient_ReleaseBuffer(a->cap, frames);
    }
}
void bobs_ain_close(uint32_t h) {
    if (!h || h > MAX_AIN || !g_in[h].used) return;
    IAudioClient_Stop(g_in[h].cl); RELEASE(g_in[h].cap); RELEASE(g_in[h].cl); CoTaskMemFree(g_in[h].dflt);
    memset(&g_in[h], 0, sizeof g_in[h]);
}

int32_t bobs_aout_open(void) {
    if (g_out) return 0;
    g_out_look = bobs_now() + 1000000000LL;
    g_out = open_client(eRender, NULL, 0, 0, 1000000);
    if (!g_out) return -1;
    HRESULT hr = IAudioClient_GetBufferSize(g_out, &g_out_frames);
    if (SUCCEEDED(hr)) hr = IAudioClient_GetService(g_out, &IID_Render, (void **)&g_render);
    if (SUCCEEDED(hr)) hr = IAudioClient_Start(g_out);
    if (FAILED(hr)) { bobs_aout_close(); return fail_hr("Audio monitoring", hr); }
    g_out_id = default_id(eRender);
    return 0;
}
// Follows the default output once a second, so monitoring goes on after headphones are plugged in or out.
static void follow_output(void) {
    if (bobs_now() < g_out_look) return;
    g_out_look = bobs_now() + 1000000000LL;
    UINT32 pad = 0; LPWSTR now = default_id(eRender);
    bool stay = g_out && SUCCEEDED(IAudioClient_GetCurrentPadding(g_out, &pad)) && (!now || (g_out_id && !wcscmp(now, g_out_id)));
    CoTaskMemFree(now);
    if (!stay) { bobs_aout_close(); bobs_aout_open(); }
}
void bobs_aout_write(const float *pcm, size_t floats) {
    UINT32 pad = 0; BYTE *p = NULL;
    follow_output();
    if (!g_out || FAILED(IAudioClient_GetCurrentPadding(g_out, &pad))) return;
    UINT32 n = (UINT32)(floats / 2), room = g_out_frames - pad;
    if (n > room) n = room;
    if (n && SUCCEEDED(IAudioRenderClient_GetBuffer(g_render, n, &p))) { memcpy(p, pcm, (size_t)n * 8); IAudioRenderClient_ReleaseBuffer(g_render, n, 0); }
}
void bobs_aout_close(void) {
    if (g_out) IAudioClient_Stop(g_out);
    RELEASE(g_render); RELEASE(g_out); CoTaskMemFree(g_out_id); g_out_id = NULL;
}
