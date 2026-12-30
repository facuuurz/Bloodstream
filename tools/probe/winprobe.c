// Reports what a Windows machine offers to Bloodstream: GPUs, outputs, capture APIs, encoders, audio endpoints.
#define COBJMACROS
#define INITGUID
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_2.h>
#include <mfapi.h>
#include <mftransform.h>
#include <mfidl.h>
#include <mferror.h>
#include <mmdeviceapi.h>
#include <stdio.h>

static const GUID CLSID_Enum = {0xBCDE0395,0xE52F,0x467C,{0x8E,0x3D,0xC4,0x57,0x92,0x91,0x69,0x2E}};
static const GUID IID_Enum = {0xA95664D2,0x9614,0x4F35,{0xA7,0x46,0xDE,0x8D,0xB6,0x36,0x17,0xE6}};

static void enc(const char *name, GUID major, GUID sub, UINT32 flags) {
    MFT_REGISTER_TYPE_INFO out = { major, sub };
    IMFActivate **acts = NULL; UINT32 n = 0;
    GUID cat = IsEqualGUID(&major, &MFMediaType_Video) ? MFT_CATEGORY_VIDEO_ENCODER : MFT_CATEGORY_AUDIO_ENCODER;
    HRESULT hr = MFTEnumEx(cat, flags, NULL, &out, &acts, &n);
    printf("%s: hr=%08lx count=%u\n", name, hr, n);
    for (UINT32 i = 0; i < n; i++) {
        WCHAR *s = NULL; UINT32 l = 0;
        if (SUCCEEDED(IMFActivate_GetAllocatedString(acts[i], &MFT_FRIENDLY_NAME_Attribute, &s, &l))) { printf("  - %ls\n", s); CoTaskMemFree(s); }
        IMFActivate_Release(acts[i]);
    }
    if (acts) CoTaskMemFree(acts);
}

int main(void) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    OSVERSIONINFOEXW v = { sizeof v };
    typedef LONG (WINAPI *RGV)(void *); RGV rgv = (RGV)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (rgv) rgv(&v);
    printf("os %lu.%lu.%lu screen %dx%d cpus %lu\n", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    DWORD sid = 0; ProcessIdToSessionId(GetCurrentProcessId(), &sid); printf("session %lu\n", sid);
    IDXGIFactory1 *f = NULL; CreateDXGIFactory1(&IID_IDXGIFactory1, (void **)&f);
    IDXGIAdapter1 *a = NULL;
    for (UINT i = 0; f && IDXGIFactory1_EnumAdapters1(f, i, &a) == S_OK; i++) {
        DXGI_ADAPTER_DESC1 d; IDXGIAdapter1_GetDesc1(a, &d);
        printf("adapter %u: %ls flags=%u\n", i, d.Description, d.Flags);
        ID3D11Device *dev = NULL; ID3D11DeviceContext *ctx = NULL; D3D_FEATURE_LEVEL fl = 0;
        HRESULT hr = D3D11CreateDevice((IDXGIAdapter *)a, D3D_DRIVER_TYPE_UNKNOWN, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx);
        printf("  d3d11 hr=%08lx fl=%x\n", hr, fl);
        void *d12 = NULL; hr = D3D12CreateDevice((IUnknown *)a, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, &d12); printf("  d3d12 hr=%08lx\n", hr);
        IDXGIOutput *o = NULL;
        for (UINT j = 0; IDXGIAdapter1_EnumOutputs(a, j, &o) == S_OK; j++) {
            DXGI_OUTPUT_DESC od; IDXGIOutput_GetDesc(o, &od);
            printf("  output %u: %ls %ldx%ld\n", j, od.DeviceName, od.DesktopCoordinates.right - od.DesktopCoordinates.left, od.DesktopCoordinates.bottom - od.DesktopCoordinates.top);
            IDXGIOutput1 *o1 = NULL;
            if (dev && SUCCEEDED(IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput1, (void **)&o1))) {
                IDXGIOutputDuplication *dup = NULL;
                hr = IDXGIOutput1_DuplicateOutput(o1, (IUnknown *)dev, &dup);
                printf("    duplicate hr=%08lx\n", hr);
                for (int k = 0; dup && k < 3; k++) {
                    DXGI_OUTDUPL_FRAME_INFO fi; IDXGIResource *r = NULL;
                    hr = IDXGIOutputDuplication_AcquireNextFrame(dup, 500, &fi, &r);
                    printf("    acquire hr=%08lx accum=%u\n", hr, SUCCEEDED(hr) ? fi.AccumulatedFrames : 0);
                    if (SUCCEEDED(hr)) { IDXGIResource_Release(r); IDXGIOutputDuplication_ReleaseFrame(dup); }
                    SetCursorPos(100 + k * 30, 100);
                }
            }
        }
    }
    ID3D11Device *w = NULL; HRESULT hw = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &w, NULL, NULL);
    printf("warp video-support hr=%08lx\n", hw);
    HMODULE rt = LoadLibraryW(L"GraphicsCapture.dll"); printf("GraphicsCapture.dll %s\n", rt ? "present" : "missing");
    HRESULT hr = MFStartup(MF_VERSION, 0); printf("MFStartup hr=%08lx\n", hr);
    enc("h264 hardware", MFMediaType_Video, MFVideoFormat_H264, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER);
    enc("h264 software", MFMediaType_Video, MFVideoFormat_H264, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_ASYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER);
    enc("hevc any", MFMediaType_Video, MFVideoFormat_HEVC, MFT_ENUM_FLAG_ALL);
    enc("aac", MFMediaType_Audio, MFAudioFormat_AAC, MFT_ENUM_FLAG_ALL);
    IMFAttributes *at = NULL; MFCreateAttributes(&at, 1); IMFAttributes_SetGUID(at, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, &MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    IMFActivate **cams = NULL; UINT32 nc = 0; hr = MFEnumDeviceSources(at, &cams, &nc); printf("cameras hr=%08lx count=%u\n", hr, nc);
    IMMDeviceEnumerator *en = NULL; hr = CoCreateInstance(&CLSID_Enum, NULL, CLSCTX_ALL, &IID_Enum, (void **)&en); printf("mmdevice hr=%08lx\n", hr);
    for (int flow = 0; en && flow < 2; flow++) {
        IMMDeviceCollection *c = NULL; UINT n = 0; hr = IMMDeviceEnumerator_EnumAudioEndpoints(en, flow ? eCapture : eRender, DEVICE_STATE_ACTIVE, &c);
        if (c) IMMDeviceCollection_GetCount(c, &n); printf("%s endpoints hr=%08lx count=%u\n", flow ? "capture" : "render", hr, n);
    }
    return 0;
}
