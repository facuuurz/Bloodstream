// Direct3D 11 device, source textures and the scene compositor.
#include "host.h"
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <roapi.h>

Gpu G;
Src g_src[MAX_SRC + 1];

typedef struct Cb { float box[4], rot[4], uv[4], col[4], prm[4], out[4], tone[4]; } Cb;

static const char HLSL[] =
"cbuffer C : register(b0) { float4 box, rot, uv, col, prm, o, tone; };\n" // tone light contrast color; box cx cy w h; rot cos sin target; prm radius stroke shrink opaque; o solid plane key strength
"Texture2D t : register(t0); SamplerState s : register(s0);\n"
"struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; float2 q : TEXCOORD1; };\n"
"V vs(uint i : SV_VertexID) { V v; float2 c = float2(i & 1, i >> 1); float pad = 1 - o.y;\n"
"  float2 h = box.zw * 0.5, l = (c * 2 - 1) * (h + pad); v.q = l; v.uv = lerp(uv.xy, uv.zw, l / (2 * h) + 0.5);\n"
"  float2 r = float2(l.x * rot.x - l.y * rot.y, l.x * rot.y + l.y * rot.x) + box.xy;\n"
"  v.p = float4(r.x / rot.z * 2 - 1, 1 - r.y / rot.w * 2, 0, 1); return v; }\n"
"float4 tap(float2 uv) { float2 a = ddx(uv) * 0.25, b = ddy(uv) * 0.25;\n"
"  [branch] if (prm.z < 1) return t.SampleLevel(s, uv, 0);\n"
"  return (t.SampleLevel(s, uv + a + b, 0) + t.SampleLevel(s, uv + a - b, 0) + t.SampleLevel(s, uv - a + b, 0) + t.SampleLevel(s, uv - a - b, 0)) * 0.25; }\n"
"float4 ps(V v) : SV_Target { float2 h = box.zw * 0.5; float r = min(prm.x, min(h.x, h.y));\n"
"  float2 d = abs(v.q) - h + r; float sd = length(max(d, 0)) + min(max(d.x, d.y), 0) - r;\n"
"  float cov = saturate(0.5 - sd); if (prm.y > 0) cov *= saturate(sd + prm.y + 0.5);\n"
"  float2 lo = min(uv.xy, uv.zw), hi = max(uv.xy, uv.zw);\n"
"  float4 c = o.x > 0 ? float4(1, 1, 1, 1) : tap(clamp(v.uv, lo, hi)); if (prm.w > 0) c.a = 1;\n"
"  if (o.z > 0) { float k = o.z > 1.5 ? c.b : c.g, m = o.z > 1.5 ? max(c.r, c.g) : max(c.r, c.b), e = k - m, z = lerp(0.42, 0.02, o.w);\n"
"    c.a *= 1 - smoothstep(z, z + 0.16, e); if (o.z > 1.5) c.b = min(c.b, m); else c.g = min(c.g, m); }\n" // what is left loses its colored edge
"  if (any(tone)) { float y = dot(c.rgb, float3(0.2126, 0.7152, 0.0722)); c.rgb = saturate((lerp(y.xxx, c.rgb, 1 + tone.z) - 0.5) * (1 + tone.y) + 0.5 + tone.x * 0.5); }\n"
"  c *= col; float a = c.a * cov; return float4(c.rgb * a, a); }\n"
"float4 copy(V v) : SV_Target { return float4(tap(v.uv).rgb, 1); }\n"
"float3 rgb(V v) { return tap(v.uv).rgb; }\n"
"float4 luma(V v) : SV_Target { return (dot(rgb(v), float3(0.2126, 0.7152, 0.0722)) * 219 + 16) / 255; }\n"
"float4 chroma(V v) : SV_Target { float3 c = rgb(v); float y = dot(c, float3(0.2126, 0.7152, 0.0722));\n"
"  return float4(((c.b - y) / 1.8556 * 224 + 128) / 255, ((c.r - y) / 1.5748 * 224 + 128) / 255, 0, 1); }\n";

static ID3D11VertexShader *g_vs;
static ID3D11PixelShader *g_ps, *g_plane[3];
static ID3D11Buffer *g_cb;
static ID3D11SamplerState *g_samp;
static ID3D11BlendState *g_blend, *g_noblend;
static ID3D11RasterizerState *g_raster;
static UINT g_cw, g_ch;
static struct { ID3D11Texture2D *tex; ID3D11RenderTargetView *rtv; ID3D11ShaderResourceView *srv; } g_canvas[2];

#define RING 3
typedef struct View {
    ID3D11Texture2D *tex, *stage[RING];
    ID3D11RenderTargetView *rtv;
    UINT w, h; uint64_t posted, taken;
    uint8_t *front; uint64_t seq; UINT fw, fh; size_t cap;
    SRWLOCK lock;
} View;
static View g_view[2] = { { .lock = SRWLOCK_INIT }, { .lock = SRWLOCK_INIT } };

static ID3DBlob *compile(const char *entry, const char *target) {
    ID3DBlob *code = NULL, *err = NULL;
    HRESULT hr = D3DCompile(HLSL, sizeof HLSL - 1, "bloodstream", NULL, NULL, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &err);
    if (FAILED(hr)) fail(-1, "shader %s: %s", entry, err ? (char *)ID3D10Blob_GetBufferPointer(err) : "compiler missing");
    RELEASE(err);
    return code;
}
static ID3D11PixelShader *pixel(const char *entry) {
    ID3D11PixelShader *p = NULL; ID3DBlob *b = compile(entry, "ps_4_0");
    if (b) { ID3D11Device_CreatePixelShader(G.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &p); RELEASE(b); }
    return p;
}

int32_t bobs_open(uint32_t force_software) {
    if (G.dev) return 0;
    HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return fail_hr("Windows Runtime start", hr);
    const D3D_FEATURE_LEVEL want[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    const struct { D3D_DRIVER_TYPE type; UINT flags; } tries[] = {
        { D3D_DRIVER_TYPE_HARDWARE, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT },
        { D3D_DRIVER_TYPE_HARDWARE, D3D11_CREATE_DEVICE_BGRA_SUPPORT }, { D3D_DRIVER_TYPE_WARP, D3D11_CREATE_DEVICE_BGRA_SUPPORT } };
    for (size_t i = force_software ? 2 : 0; i < 3 && !G.dev; i++)
        hr = D3D11CreateDevice(NULL, tries[i].type, NULL, tries[i].flags, want, 4, D3D11_SDK_VERSION, &G.dev, NULL, &G.ctx);
    if (!G.dev) return fail_hr("Direct3D 11 device", hr);
    ID3D11Multithread *mt = NULL;
    if (SUCCEEDED(ID3D11DeviceContext_QueryInterface(G.ctx, &IID_ID3D11Multithread, (void **)&mt))) { ID3D11Multithread_SetMultithreadProtected(mt, TRUE); RELEASE(mt); }
    IDXGIDevice *dx = NULL; IDXGIAdapter *ad = NULL; DXGI_ADAPTER_DESC d;
    if (SUCCEEDED(ID3D11Device_QueryInterface(G.dev, &IID_IDXGIDevice, (void **)&dx)) && SUCCEEDED(IDXGIDevice_GetAdapter(dx, &ad)) && SUCCEEDED(IDXGIAdapter_GetDesc(ad, &d))) {
        put_utf8(d.Description, G.name, sizeof G.name);
        G.software = d.VendorId == 0x1414; // Microsoft Basic Render Driver
        LARGE_INTEGER v = { 0 }; G.driver[0] = 0;
        if (SUCCEEDED(IDXGIAdapter_CheckInterfaceSupport(ad, &IID_IDXGIDevice, &v)))
            snprintf(G.driver, sizeof G.driver, "%u.%u.%u.%u", HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart));
    }
    RELEASE(ad); RELEASE(dx);

    ID3DBlob *b = compile("vs", "vs_4_0");
    if (!b) return -1;
    hr = ID3D11Device_CreateVertexShader(G.dev, ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(b), NULL, &g_vs); RELEASE(b);
    g_ps = pixel("ps"); g_plane[0] = pixel("copy"); g_plane[1] = pixel("luma"); g_plane[2] = pixel("chroma");
    if (FAILED(hr) || !g_ps || !g_plane[0] || !g_plane[1] || !g_plane[2]) return fail(-1, "the GPU rejected the compositor shaders");
    D3D11_BUFFER_DESC bd = { sizeof(Cb), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
    ID3D11Device_CreateBuffer(G.dev, &bd, NULL, &g_cb);
    D3D11_SAMPLER_DESC sd = { .Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR, .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP, .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP,
                              .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP, .MaxAnisotropy = 1, .ComparisonFunc = D3D11_COMPARISON_NEVER, .MaxLOD = D3D11_FLOAT32_MAX };
    ID3D11Device_CreateSamplerState(G.dev, &sd, &g_samp);
    D3D11_BLEND_DESC ld = { 0 };
    ld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    ld.RenderTarget[0].SrcBlend = ld.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    ld.RenderTarget[0].DestBlend = ld.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    ld.RenderTarget[0].BlendOp = ld.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    ID3D11Device_CreateBlendState(G.dev, &ld, &g_noblend);
    ld.RenderTarget[0].BlendEnable = TRUE;
    ID3D11Device_CreateBlendState(G.dev, &ld, &g_blend);
    D3D11_RASTERIZER_DESC rd = { .FillMode = D3D11_FILL_SOLID, .CullMode = D3D11_CULL_NONE, .DepthClipEnable = TRUE };
    ID3D11Device_CreateRasterizerState(G.dev, &rd, &g_raster);
    return g_cb && g_samp && g_blend && g_noblend && g_raster ? 0 : fail(-1, "Direct3D 11 state creation failed");
}

static void free_view(View *v) {
    RELEASE(v->rtv); RELEASE(v->tex);
    for (int i = 0; i < RING; i++) RELEASE(v->stage[i]);
    v->w = v->h = 0; v->posted = v->taken = 0;
}
static void free_canvas(void) { for (int i = 0; i < 2; i++) { RELEASE(g_canvas[i].srv); RELEASE(g_canvas[i].rtv); RELEASE(g_canvas[i].tex); } g_cw = g_ch = 0; }

void bobs_close(void) {
    for (uint32_t i = 1; i <= MAX_SRC; i++) bobs_src_close(i);
    encode_release_gpu(); free_canvas();
    for (int i = 0; i < 2; i++) { free_view(&g_view[i]); AcquireSRWLockExclusive(&g_view[i].lock); free(g_view[i].front); g_view[i].front = NULL; g_view[i].cap = 0; ReleaseSRWLockExclusive(&g_view[i].lock); }
    RELEASE(g_vs); RELEASE(g_ps); for (int i = 0; i < 3; i++) RELEASE(g_plane[i]);
    RELEASE(g_cb); RELEASE(g_samp); RELEASE(g_blend); RELEASE(g_noblend); RELEASE(g_raster);
    RELEASE(G.ctx); RELEASE(G.dev);
}

int32_t bobs_gpu_ok(void) { return G.dev && ID3D11Device_GetDeviceRemovedReason(G.dev) == S_OK; }

static bool target(UINT w, UINT h, DXGI_FORMAT f, ID3D11Texture2D **t, ID3D11RenderTargetView **rtv, ID3D11ShaderResourceView **srv) {
    D3D11_TEXTURE2D_DESC d = { .Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .Format = f, .SampleDesc = { 1, 0 },
                               .BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE };
    return SUCCEEDED(ID3D11Device_CreateTexture2D(G.dev, &d, NULL, t)) && SUCCEEDED(ID3D11Device_CreateRenderTargetView(G.dev, (ID3D11Resource *)*t, NULL, rtv))
        && (!srv || SUCCEEDED(ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)*t, NULL, srv)));
}

int32_t bobs_canvas(uint32_t w, uint32_t h) {
    if (!G.dev) return -1;
    if (w == g_cw && h == g_ch) return 0;
    if (w < 16 || h < 16 || w > 8192 || h > 8192) return fail(-1, "canvas size %ux%u is out of range", w, h);
    free_canvas();
    for (int i = 0; i < 2; i++)
        if (!target(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, &g_canvas[i].tex, &g_canvas[i].rtv, &g_canvas[i].srv)) return fail(-1, "not enough GPU memory for a %ux%u canvas", w, h);
    g_cw = w; g_ch = h;
    return 0;
}
ID3D11ShaderResourceView *canvas_srv(uint32_t t) { return g_canvas[t & 1].srv; }
void canvas_size(UINT *w, UINT *h) { *w = g_cw; *h = g_ch; }

static void begin(ID3D11RenderTargetView *rtv, UINT w, UINT h, ID3D11PixelShader *ps, bool blend) {
    ID3D11ShaderResourceView *none = NULL; ID3D11DeviceContext_PSSetShaderResources(G.ctx, 0, 1, &none);
    D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 };
    ID3D11DeviceContext_OMSetRenderTargets(G.ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_RSSetViewports(G.ctx, 1, &vp);
    ID3D11DeviceContext_RSSetState(G.ctx, g_raster);
    ID3D11DeviceContext_OMSetBlendState(G.ctx, blend ? g_blend : g_noblend, NULL, 0xffffffffu);
    ID3D11DeviceContext_IASetInputLayout(G.ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(G.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11DeviceContext_VSSetShader(G.ctx, g_vs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(G.ctx, ps, NULL, 0);
    ID3D11DeviceContext_VSSetConstantBuffers(G.ctx, 0, 1, &g_cb);
    ID3D11DeviceContext_PSSetConstantBuffers(G.ctx, 0, 1, &g_cb);
    ID3D11DeviceContext_PSSetSamplers(G.ctx, 0, 1, &g_samp);
}
static void draw(const Cb *c, ID3D11ShaderResourceView *srv) {
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(ID3D11DeviceContext_Map(G.ctx, (ID3D11Resource *)g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    memcpy(m.pData, c, sizeof *c); ID3D11DeviceContext_Unmap(G.ctx, (ID3D11Resource *)g_cb, 0);
    ID3D11DeviceContext_PSSetShaderResources(G.ctx, 0, 1, &srv);
    ID3D11DeviceContext_Draw(G.ctx, 4, 0);
}
// Full-target pass: mode 0 copies, 1 writes BT.709 luma, 2 interleaved chroma. `sx` is source pixels per target pixel.
void draw_plane(ID3D11RenderTargetView *rtv, UINT w, UINT h, ID3D11ShaderResourceView *srv, int mode, float sx, float sy) {
    begin(rtv, w, h, g_plane[mode], false);
    Cb c = { { w * 0.5f, h * 0.5f, (float)w, (float)h }, { 1, 0, (float)w, (float)h }, { 0, 0, 1, 1 }, { 1, 1, 1, 1 }, { 0, 0, sx > 2.05f || sy > 2.05f ? 1.0f : 0.0f, 0 }, { 0, 1 } };
    draw(&c, srv);
}

int32_t bobs_compose(uint32_t t, const bobs_layer *l, size_t n) {
    if (!G.dev) return -1;
    t &= 1;
    if (!g_canvas[t].rtv) return fail(-1, "no canvas");
    const float black[4] = { 0, 0, 0, 1 };
    begin(g_canvas[t].rtv, g_cw, g_ch, g_ps, true);
    bool was_plain = false;
    ID3D11DeviceContext_ClearRenderTargetView(G.ctx, g_canvas[t].rtv, black);
    for (size_t i = 0; i < n; i++, l++) {
        bool solid = (l->flags & (BOBS_SOLID | BOBS_RING)) != 0; const Src *s = NULL;
        if (!solid) { if (!l->tex || l->tex > MAX_SRC || !g_src[l->tex].used || !g_src[l->tex].srv) continue; s = &g_src[l->tex]; }
        if (!(l->w > 0) || !(l->h > 0)) continue;
        float du = s ? (l->u1 - l->u0) * (float)s->w / l->w : 0, dv = s ? (l->v1 - l->v0) * (float)s->h / l->h : 0;
        bool shrink = du > 2.05f || du < -2.05f || dv > 2.05f || dv < -2.05f; // bilinear alone covers 2:1
        float key = !s ? 0 : l->flags & BOBS_KEY_GREEN ? 1.0f : l->flags & BOBS_KEY_BLUE ? 2.0f : 0;
        bool plain = s && s->opaque && l->radius <= 0 && l->sin == 0 && l->a >= 1 && l->r >= 1 && l->g >= 1 && l->b >= 1 && !shrink && !key && !(l->flags >> 8); // the usual full-frame capture: no blending, no edge maths
        Cb c = { { l->cx, l->cy, l->w, l->h }, { l->cos, l->sin, (float)g_cw, (float)g_ch }, { l->u0, l->v0, l->u1, l->v1 }, { l->r, l->g, l->b, l->a },
                 { l->radius, (l->flags & BOBS_RING) ? (l->stroke > 0.5f ? l->stroke : 0.5f) : 0, shrink ? 1.0f : 0.0f, s && s->opaque ? 1.0f : 0.0f }, { solid ? 1.0f : 0.0f, plain ? 1.0f : 0.0f, key, l->stroke },
                 { (float)(int8_t)(l->flags >> 8) / 127, (float)(int8_t)(l->flags >> 16) / 127, (float)(int8_t)(l->flags >> 24) / 127, 0 } };
        if (plain != was_plain) {
            ID3D11DeviceContext_PSSetShader(G.ctx, plain ? g_plane[0] : g_ps, NULL, 0);
            ID3D11DeviceContext_OMSetBlendState(G.ctx, plain ? g_noblend : g_blend, NULL, 0xffffffffu);
            was_plain = plain;
        }
        draw(&c, s ? s->srv : NULL);
    }
    return 0;
}

static bool stage_tex(UINT w, UINT h, ID3D11Texture2D **out) {
    D3D11_TEXTURE2D_DESC d = { .Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = { 1, 0 },
                               .Usage = D3D11_USAGE_STAGING, .CPUAccessFlags = D3D11_CPU_ACCESS_READ };
    return SUCCEEDED(ID3D11Device_CreateTexture2D(G.dev, &d, NULL, out));
}
static void collect(View *v, bool block) {
    if (v->taken == v->posted) return;
    D3D11_MAPPED_SUBRESOURCE m; ID3D11Resource *r = (ID3D11Resource *)v->stage[v->taken % RING];
    if (FAILED(ID3D11DeviceContext_Map(G.ctx, r, 0, D3D11_MAP_READ, block ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT, &m))) return;
    size_t need = (size_t)v->w * v->h * 4;
    AcquireSRWLockExclusive(&v->lock);
    if (v->cap < need) { free(v->front); v->front = malloc(need); v->cap = v->front ? need : 0; }
    if (v->front) {
        for (UINT y = 0; y < v->h; y++) memcpy(v->front + (size_t)y * v->w * 4, (uint8_t *)m.pData + (size_t)y * m.RowPitch, (size_t)v->w * 4);
        v->fw = v->w; v->fh = v->h; v->seq++;
    }
    ReleaseSRWLockExclusive(&v->lock);
    ID3D11DeviceContext_Unmap(G.ctx, r, 0);
    v->taken++;
}
// Scales the canvas to the preview size and reads it back without stalling: pixels arrive one or two frames later.
void bobs_preview_post(uint32_t t, uint32_t w, uint32_t h) {
    if (!G.dev) return;
    View *v = &g_view[t & 1];
    if (!g_canvas[t & 1].srv || w < 2 || h < 2) return;
    if (v->w != w || v->h != h) {
        free_view(v);
        if (!target(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, &v->tex, &v->rtv, NULL)) return;
        for (int i = 0; i < RING; i++) if (!stage_tex(w, h, &v->stage[i])) return;
        v->w = w; v->h = h;
    }
    collect(v, v->posted - v->taken >= RING);
    draw_plane(v->rtv, w, h, g_canvas[t & 1].srv, 0, (float)g_cw / w, (float)g_ch / h);
    ID3D11DeviceContext_CopyResource(G.ctx, (ID3D11Resource *)v->stage[v->posted % RING], (ID3D11Resource *)v->tex);
    v->posted++;
    ID3D11DeviceContext_Flush(G.ctx);
    collect(v, false);
}
uint64_t bobs_preview_take(uint32_t t, uint64_t seen, uint8_t *out, size_t cap, uint32_t *w, uint32_t *h) {
    View *v = &g_view[t & 1]; uint64_t got = seen;
    AcquireSRWLockShared(&v->lock);
    size_t need = (size_t)v->fw * v->fh * 4;
    *w = v->fw; *h = v->fh;
    if (v->front && v->seq != seen && need <= cap) { memcpy(out, v->front, need); got = v->seq; }
    ReleaseSRWLockShared(&v->lock);
    return got;
}

// --- source table ---
uint32_t src_alloc(void) {
    if (!G.dev) return 0;
    for (uint32_t i = 1; i <= MAX_SRC; i++) if (!g_src[i].used) { memset(&g_src[i], 0, sizeof g_src[i]); g_src[i].used = true; return i; }
    fail(-1, "too many live sources (limit %d)", MAX_SRC);
    return 0;
}
bool src_texture(Src *s, UINT w, UINT h) {
    if (s->tex && s->w == w && s->h == h) return true;
    RELEASE(s->srv); RELEASE(s->tex);
    D3D11_TEXTURE2D_DESC d = { .Width = w, .Height = h, .MipLevels = 1, .ArraySize = 1, .Format = DXGI_FORMAT_B8G8R8A8_UNORM, .SampleDesc = { 1, 0 }, .BindFlags = D3D11_BIND_SHADER_RESOURCE };
    if (FAILED(ID3D11Device_CreateTexture2D(G.dev, &d, NULL, &s->tex)) || FAILED(ID3D11Device_CreateShaderResourceView(G.dev, (ID3D11Resource *)s->tex, NULL, &s->srv))) { RELEASE(s->tex); return false; }
    s->w = w; s->h = h;
    return true;
}
void src_upload(Src *s, const uint8_t *bgra, UINT stride) {
    if (!s->tex) return;
    ID3D11DeviceContext_UpdateSubresource(G.ctx, (ID3D11Resource *)s->tex, 0, NULL, bgra, stride, 0);
    s->frames++; s->state = 1;
}
void bobs_pump(void) { for (uint32_t i = 1; i <= MAX_SRC; i++) if (g_src[i].used && g_src[i].pump) g_src[i].pump(&g_src[i]); }
void bobs_src_info(uint32_t id, bobs_src *out) {
    memset(out, 0, sizeof *out);
    if (id && id <= MAX_SRC && g_src[id].used) { const Src *s = &g_src[id]; out->w = s->w; out->h = s->h; out->state = (uint32_t)s->state; out->frames = s->frames; }
}
void bobs_src_close(uint32_t id) {
    if (!id || id > MAX_SRC || !g_src[id].used) return;
    Src *s = &g_src[id];
    if (s->stop) s->stop(s);
    RELEASE(s->srv); RELEASE(s->tex);
    memset(s, 0, sizeof *s);
}
