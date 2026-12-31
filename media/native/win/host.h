// Shared internals of the Windows host. Not part of the ABI.
#pragma once
#define COBJMACROS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../bobs.h"

#define RELEASE(p) do { if (p) { ((IUnknown *)(p))->lpVtbl->Release((IUnknown *)(p)); (p) = NULL; } } while (0)
#define MAX_SRC 64

typedef struct Src Src;
struct Src {
    bool used, opaque, cursor;
    volatile LONG state; // bobs_src.state
    UINT w, h;
    uint32_t frames;
    ID3D11Texture2D *tex;
    ID3D11ShaderResourceView *srv;
    void (*pump)(Src *);
    void (*stop)(Src *);
    void *priv;
};

typedef struct Gpu {
    ID3D11Device *dev;
    ID3D11DeviceContext *ctx;
    bool software;
    char name[128], driver[32];
} Gpu;

extern Gpu G;
extern Src g_src[MAX_SRC + 1];

int32_t fail(int32_t code, const char *fmt, ...);
int32_t fail_hr(const char *what, HRESULT hr);
WCHAR  *wide(const uint8_t *s, size_t n);            // malloc'd
size_t  put_utf8(const WCHAR *w, char *out, size_t cap); // tabs and newlines become spaces
size_t  copy_out(const char *s, size_t n, uint8_t *out, size_t cap);
typedef struct Text { char *p; size_t n, cap; } Text;
void    text_add(Text *t, const char *fmt, ...);
void    text_addw(Text *t, const WCHAR *w);

uint32_t src_alloc(void);
bool     src_texture(Src *s, UINT w, UINT h);        // (re)creates the BGRA texture and its view
void     src_upload(Src *s, const uint8_t *bgra, UINT stride);
ID3D11ShaderResourceView *canvas_srv(uint32_t target);
void     canvas_size(UINT *w, UINT *h);
void     draw_plane(ID3D11RenderTargetView *rtv, UINT w, UINT h, ID3D11ShaderResourceView *srv, int mode, float texel_x, float texel_y);
void     encode_release_gpu(void);
void     list_media_devices(uint32_t what, Text *t);
void     list_encoders(Text *t);
bool     mf_ready(void);
void     trace(const char *fmt, ...);                 // to stderr when BLOOD_OBS_TRACE is set
void     com_ready(void);                            // lets every thread use COM, whichever asks first
int64_t  hns_now(void);
