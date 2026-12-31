// Development host for Linux: the same ABI as the Windows host with X11 screen capture, a software compositor and
// FFmpeg encoders. It exists to run and test the Blood side without Windows; it is not a supported release target.
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xfixes.h>
#include <errno.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <fontconfig/fontconfig.h>
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <math.h>
#include <netdb.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/resource.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#include "bobs.h"
#include "cpu.h"
#include "diag.h"
#include "outline.h"

#define MAX_SRC 64
static char g_err[512];
static int32_t fail(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(g_err, sizeof g_err, fmt, ap); va_end(ap); return -1; }
static size_t copy_out(const char *s, size_t n, uint8_t *out, size_t cap) { if (out && cap) memcpy(out, s, n < cap ? n : cap); return n; }
static char *cstr(const uint8_t *s, size_t n) { char *p = malloc(n + 1); memcpy(p, s, n); p[n] = 0; return p; }

// The engine, writer and uplink each hold a worker for the whole run, so the pool needs more slots than small CPUs have.
__attribute__((constructor)) static void pool_floor(void) { setenv("BLOOD_THREADS", "8", 0); }

int64_t bobs_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; }
void bobs_wait_until(int64_t ns) { struct timespec t = { ns / 1000000000LL, ns % 1000000000LL }; while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL) == EINTR) {} }
size_t bobs_error(uint8_t *out, size_t cap) { return copy_out(g_err, strlen(g_err), out, cap); }

static Display *g_x; static Window g_root;
static int quiet(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }
static Display *lists_display(void) { static _Thread_local Display *d; if (!d) { d = XOpenDisplay(NULL); XSetErrorHandler(quiet); } return d; }

size_t bobs_list(uint32_t what, uint8_t *out, size_t cap) {
    char b[8192]; size_t n = 0; Display *d = lists_display(); b[0] = 0;
    if (what == BOBS_LIST_MONITORS && d) n = (size_t)snprintf(b, sizeof b, ":0\tX11 screen\t0\t0\t%d\t%d\t1\n", DisplayWidth(d, 0), DisplayHeight(d, 0));
    else if (what == BOBS_LIST_WINDOWS && d) {
        Window r, p, *k = NULL; unsigned c = 0;
        if (XQueryTree(d, DefaultRootWindow(d), &r, &p, &k, &c)) for (unsigned i = 0; i < c && n < sizeof b - 600; i++) {
            char *name = NULL; XWindowAttributes a;
            if (XGetWindowAttributes(d, k[i], &a) && a.map_state == IsViewable && a.width > 32 && XFetchName(d, k[i], &name) && name) n += (size_t)snprintf(b + n, sizeof b - n, "%lu\t%.200s\t%d\t%d\t%d\t%d\tx11\n", k[i], name, a.x, a.y, a.width, a.height);
            if (name) XFree(name);
        }
        if (k) XFree(k);
    } else if (what == BOBS_LIST_MICS) n = (size_t)snprintf(b, sizeof b, "tone\tTest tone (development)\n");
    else if (what == BOBS_LIST_SPEAKERS) n = (size_t)snprintf(b, sizeof b, "pulse\tTest pulses (development)\n");
    else if (what == BOBS_LIST_WEBCAMS) n = (size_t)snprintf(b, sizeof b, "pattern\tTest pattern (development)\n");
    else if (what == BOBS_LIST_ENCODERS) n = (size_t)snprintf(b, sizeof b, "%ssoftware\tx264 (development)\n", fault_extra() ? "hardware\t" FAULT_NAME "\n" : "");
    else if (what == BOBS_LIST_GPU) n = (size_t)snprintf(b, sizeof b, "software\tCPU compositor (development)\n");
    else if (what == BOBS_LIST_FONTS) {
        FcPattern *q = FcPatternCreate(); FcObjectSet *o = FcObjectSetBuild(FC_FAMILY, NULL); FcFontSet *set = FcFontList(NULL, q, o);
        for (int i = 0; set && i < set->nfont && n < sizeof b - 300; i++) {
            FcChar8 *f = NULL; char row[260]; if (FcPatternGetString(set->fonts[i], FC_FAMILY, 0, &f) || strlen((char *)f) > 120) continue;
            snprintf(row, sizeof row, "%s\t%s\n", (char *)f, (char *)f); if (!strstr(b, row)) n += (size_t)snprintf(b + n, sizeof b - n, "%s", row);
        }
        if (set) FcFontSetDestroy(set); FcObjectSetDestroy(o); FcPatternDestroy(q);
    }
    else if (what == BOBS_LIST_CPU) n = cpu_row(b, sizeof b);
    return copy_out(b, n, out, cap);
}
void bobs_stats_read(const uint8_t *dir, size_t n, bobs_stats *o) {
    struct rusage u; getrusage(RUSAGE_SELF, &u); memset(o, 0, sizeof *o);
    o->cpu_ns = (u.ru_utime.tv_sec + u.ru_stime.tv_sec) * 1000000000LL + (u.ru_utime.tv_usec + u.ru_stime.tv_usec) * 1000LL;
    long pages = 0, rss = 0; FILE *f = fopen("/proc/self/statm", "r"); if (f) { if (fscanf(f, "%ld %ld", &pages, &rss) == 2) o->rss = (uint64_t)rss * (uint64_t)sysconf(_SC_PAGESIZE); fclose(f); }
    char *p = cstr(dir, n); struct statvfs v; if (!statvfs(p[0] ? p : ".", &v)) o->disk_free = (uint64_t)v.f_bavail * v.f_frsize; free(p);
    o->cpus = (uint32_t)sysconf(_SC_NPROCESSORS_ONLN);
}
void bobs_input_read(bobs_input *o) {
    static _Thread_local Display *d; Window r, c; int x = 0, y = 0, wx, wy; unsigned m = 0; char keys[32]; memset(o, 0, sizeof *o);
    if (!d) d = XOpenDisplay(NULL);
    if (!d) return;
    XQueryPointer(d, DefaultRootWindow(d), &r, &c, &x, &y, &wx, &wy, &m); o->x = (float)x; o->y = (float)y;
    if (m & Button1Mask) { o->buttons |= 1; o->keys[0] |= 2; }
    if (m & Button3Mask) { o->buttons |= 2; o->keys[0] |= 4; }
    if (m & ShiftMask) o->keys[0] |= 1u << 16;
    if (m & ControlMask) { o->keys[0] |= 1u << 17; o->keys[5] |= 1u << 2; }
    if (m & Mod1Mask) { o->keys[0] |= 1u << 18; o->keys[5] |= 1u << 4; }
    XQueryKeymap(d, keys);
    for (int k = 8; k < 256; k++) if (keys[k / 8] & (1 << (k % 8))) { KeySym s = XLookupKeysym(&(XKeyEvent){ .type = KeyPress, .display = d, .keycode = (unsigned)k }, 0); int v = s >= 'a' && s <= 'z' ? (int)s - 32 : s >= '0' && s <= '9' ? (int)s : s >= XK_F1 && s <= XK_F24 ? (int)(s - XK_F1) + 0x70 : 0; if (v) o->keys[v >> 5] |= 1u << (v & 31); }
}
static struct { char name[64]; uint8_t val[512]; size_t n; } g_secret[8]; // memory only
int32_t bobs_secret_set(const uint8_t *name, size_t nn, const uint8_t *val, size_t vn) {
    char *k = cstr(name, nn); int at = -1;
    for (int i = 0; i < 8; i++) { if (!strcmp(g_secret[i].name, k)) { at = i; break; } if (at < 0 && !g_secret[i].name[0]) at = i; }
    if (at >= 0 && vn <= 512) { snprintf(g_secret[at].name, 64, "%s", vn ? k : ""); memcpy(g_secret[at].val, val, vn); g_secret[at].n = vn; }
    free(k); return at >= 0 ? 0 : -1;
}
size_t bobs_secret_get(const uint8_t *name, size_t nn, uint8_t *out, size_t cap) {
    char *k = cstr(name, nn); size_t n = 0; for (int i = 0; i < 8; i++) if (k[0] && !strcmp(g_secret[i].name, k)) n = copy_out((char *)g_secret[i].val, g_secret[i].n, out, cap); free(k); return n;
}

size_t bobs_pick(uint32_t k, const uint8_t *t, size_t n, uint8_t *o, size_t c) { (void)k; (void)t; (void)n; (void)o; (void)c; return 0; }
int32_t bobs_gpu_ok(void) { const char *f = getenv("BLOOD_OBS_LOSE_GPU"); return !(f && !unlink(f)); } // tests create that file
void bobs_console(void) {}
void bobs_alert(const uint8_t *t, size_t n) { fprintf(stderr, "%.*s\n", (int)n, (const char *)t); }
int32_t bobs_only_one(void) { return 1; }
int32_t bobs_hotkey_free(uint32_t mods, uint32_t vk) { const char *t = getenv("BLOOD_OBS_TAKEN_KEY"); return !(t && (uint32_t)atoi(t) == vk && mods); } // tests name a key that is taken
void bobs_cloak(uint32_t on) { (void)on; }
void bobs_reveal(const uint8_t *p, size_t n) { (void)p; (void)n; }
void bobs_launch(const uint8_t *p, size_t n) { (void)p; (void)n; }
int32_t bobs_file_check(const uint8_t *p, size_t n, uint32_t all, bobs_check *o) { (void)p; (void)n; (void)all; memset(o, 0, sizeof *o); fail("only Windows can check a recording"); return -2; }

// --- sources ---
enum { S_STILL, S_SCREEN, S_WINDOW, S_PATTERN };
typedef struct Src { bool used, opaque, cursor; int kind; uint32_t w, h, state, frames; uint8_t *px; Window win; XImage *img; XShmSegmentInfo shm; } Src;
static Src S[MAX_SRC + 1];
static uint32_t alloc_src(int kind, uint32_t w, uint32_t h) {
    for (uint32_t i = 1; i <= MAX_SRC; i++) if (!S[i].used) { memset(&S[i], 0, sizeof S[i]); S[i].used = true; S[i].kind = kind; S[i].w = w; S[i].h = h; S[i].px = calloc((size_t)w * h, 4); return i; }
    fail("too many live sources"); return 0;
}
int32_t bobs_open(uint32_t sw) { (void)sw; if (!g_x) { g_x = XOpenDisplay(NULL); XSetErrorHandler(quiet); if (g_x) g_root = DefaultRootWindow(g_x); } return 0; }
uint32_t bobs_src_monitor(const uint8_t *id, size_t n, uint32_t cursor) {
    (void)id; (void)n; if (!g_x) { fail("no X display"); return 0; }
    int w = DisplayWidth(g_x, 0), h = DisplayHeight(g_x, 0); uint32_t i = alloc_src(S_SCREEN, (uint32_t)w, (uint32_t)h); if (!i) return 0;
    Src *s = &S[i]; s->opaque = true; s->cursor = cursor; s->win = g_root;
    s->img = XShmCreateImage(g_x, DefaultVisual(g_x, 0), 24, ZPixmap, NULL, &s->shm, (unsigned)w, (unsigned)h);
    if (s->img) { s->shm.shmid = shmget(IPC_PRIVATE, (size_t)s->img->bytes_per_line * h, IPC_CREAT | 0600); s->shm.shmaddr = s->img->data = shmat(s->shm.shmid, 0, 0); XShmAttach(g_x, &s->shm); XSync(g_x, False); shmctl(s->shm.shmid, IPC_RMID, 0); }
    return i;
}
uint32_t bobs_src_window(uint64_t hwnd, uint32_t cursor) {
    XWindowAttributes a; (void)cursor; if (!g_x || !XGetWindowAttributes(g_x, (Window)hwnd, &a)) { fail("that window is closed"); return 0; }
    uint32_t i = alloc_src(S_WINDOW, (uint32_t)a.width, (uint32_t)a.height); if (i) { S[i].win = (Window)hwnd; S[i].opaque = true; } return i;
}
uint32_t bobs_src_webcam(const uint8_t *id, size_t n) { (void)id; (void)n; uint32_t i = alloc_src(S_PATTERN, 640, 360); if (i) S[i].opaque = true; return i; }
size_t bobs_src_sound(uint32_t id, float *out, size_t cap) { // a steady 880 Hz tone
    static uint64_t sent[MAX_SRC + 1]; static int64_t t0[MAX_SRC + 1]; if (!id || id > MAX_SRC || !S[id].used || S[id].kind != S_PATTERN || S[id].w != 1280) return 0;
    if (!S[id].frames || !t0[id]) { t0[id] = bobs_now(); sent[id] = 0; S[id].frames++; }
    uint64_t due = (uint64_t)((double)(bobs_now() - t0[id]) * 48e-6), n = due > sent[id] ? due - sent[id] : 0; if (n * 2 > cap) n = cap / 2;
    for (uint64_t i = 0; i < n; i++) out[i * 2] = out[i * 2 + 1] = 0.25f * (float)sin(6.283185307 * 880 * (double)(sent[id] + i) / 48000);
    sent[id] += n; return n * 2;
}
uint32_t bobs_src_media(const uint8_t *p, size_t n, uint32_t l) { (void)p; (void)n; (void)l; uint32_t i = alloc_src(S_PATTERN, 1280, 720); if (i) S[i].opaque = true; return i; }
uint32_t bobs_src_image(const uint8_t *path, size_t n) { // binary PPM only
    char *p = cstr(path, n); FILE *f = fopen(p, "rb"); free(p); unsigned w = 0, h = 0, m = 0;
    if (!f) { fail("Opening the image failed"); return 0; }
    if (fscanf(f, "P6 %u %u %u", &w, &h, &m) != 3 || m != 255 || w > 8192 || h > 8192) { fclose(f); fail("the development host reads only binary PPM images"); return 0; }
    fgetc(f); uint32_t i = alloc_src(S_STILL, w, h);
    for (size_t k = 0; i && k < (size_t)w * h; k++) { uint8_t c[3] = { 0 }; if (fread(c, 1, 3, f) != 3) break; uint8_t *d = S[i].px + k * 4; d[0] = c[2]; d[1] = c[1]; d[2] = c[0]; d[3] = 255; }
    fclose(f); if (i) S[i].state = 1; return i;
}
uint32_t bobs_src_pixels(const uint8_t *p, size_t n, uint32_t w, uint32_t h) { if (n < (size_t)w * h * 4) return 0; uint32_t i = alloc_src(S_STILL, w, h); if (i) { memcpy(S[i].px, p, (size_t)w * h * 4); S[i].state = 1; } return i; }
uint32_t bobs_src_text(const uint8_t *str, size_t n, const uint8_t *font, size_t fn, uint32_t px, uint32_t rgba, uint32_t line, uint32_t line_rgba) {
    static FT_Library lib; FT_Face face = NULL; char *fam = cstr(font, fn), *t = cstr(str, n); if (!lib) FT_Init_FreeType(&lib);
    FcPattern *q = FcNameParse((FcChar8 *)(fam[0] ? fam : "Inter")); FcPatternAddInteger(q, FC_WEIGHT, FC_WEIGHT_DEMIBOLD); FcConfigSubstitute(NULL, q, FcMatchPattern); FcDefaultSubstitute(q); FcResult rs; FcPattern *m = FcFontMatch(NULL, q, &rs); FcChar8 *file = NULL;
    if (m) FcPatternGetString(m, FC_FILE, 0, &file);
    if (px < 6) px = 6; if (px > 600) px = 600;
    uint32_t id = 0;
    if (file && !FT_New_Face(lib, (char *)file, 0, &face)) {
        FT_Set_Pixel_Sizes(face, 0, px); int lh = (int)(face->size->metrics.height >> 6), w = 0, lw = 0, lines = 1;
        for (char *c = t; *c; c++) { if (*c == '\n') { lines++; lw = 0; continue; } if (!FT_Load_Char(face, (unsigned char)*c, FT_LOAD_DEFAULT)) lw += (int)(face->glyph->advance.x >> 6); if (lw > w) w = lw; }
        if (line > OUTLINE_MAX) line = OUTLINE_MAX;
        int pad = (int)line; w += (int)px / 4 + 1 + 2 * pad; int h = lh * lines + 2 * pad; id = alloc_src(S_STILL, (uint32_t)w, (uint32_t)h); Src *s = &S[id]; int x = (int)px / 8 + pad, y = (int)(face->size->metrics.ascender >> 6) + pad;
        for (size_t k = 0; id && k < (size_t)w * (size_t)h; k++) { s->px[k * 4] = (uint8_t)(rgba >> 8); s->px[k * 4 + 1] = (uint8_t)(rgba >> 16); s->px[k * 4 + 2] = (uint8_t)(rgba >> 24); }
        for (char *c = t; id && *c; c++) {
            if (*c == '\n') { x = (int)px / 8 + pad; y += lh; continue; }
            if (FT_Load_Char(face, (unsigned char)*c, FT_LOAD_RENDER)) continue;
            FT_Bitmap *b = &face->glyph->bitmap;
            for (unsigned r = 0; r < b->rows; r++) for (unsigned k = 0; k < b->width; k++) { int dx = x + face->glyph->bitmap_left + (int)k, dy = y - face->glyph->bitmap_top + (int)r; if (dx >= 0 && dx < w && dy >= 0 && dy < h) s->px[(dy * w + dx) * 4 + 3] = (uint8_t)(b->buffer[r * (unsigned)b->pitch + k] * (rgba & 255) / 255); }
            x += (int)(face->glyph->advance.x >> 6);
        }
        FT_Done_Face(face); if (id) { text_outline(s->px, w, h, line, line_rgba); s->state = 1; }
    } else fail("no usable font");
    if (m) FcPatternDestroy(m); FcPatternDestroy(q); free(fam); free(t); return id;
}
void bobs_src_info(uint32_t id, bobs_src *o) { memset(o, 0, sizeof *o); if (id && id <= MAX_SRC && S[id].used) *o = (bobs_src){ S[id].w, S[id].h, S[id].state, S[id].frames }; }
void bobs_src_close(uint32_t id) { if (!id || id > MAX_SRC || !S[id].used) return; if (S[id].img) { XShmDetach(g_x, &S[id].shm); XDestroyImage(S[id].img); shmdt(S[id].shm.shmaddr); } free(S[id].px); memset(&S[id], 0, sizeof S[id]); }
static void cursor_into(Src *s) {
    XFixesCursorImage *c = XFixesGetCursorImage(g_x); if (!c) return;
    for (int y = 0; y < c->height; y++) for (int x = 0; x < c->width; x++) {
        int dx = c->x - c->xhot + x, dy = c->y - c->yhot + y; if (dx < 0 || dy < 0 || dx >= (int)s->w || dy >= (int)s->h) continue;
        unsigned long p = c->pixels[y * c->width + x]; unsigned a = (p >> 24) & 255; uint8_t *d = s->px + ((size_t)dy * s->w + (size_t)dx) * 4;
        for (int k = 0; k < 3; k++) d[k] = (uint8_t)(((p >> (8 * k)) & 255) + d[k] * (255 - a) / 255);
    }
    XFree(c);
}
void bobs_pump(void) {
    for (int i = 1; i <= MAX_SRC; i++) {
        Src *s = &S[i]; if (!s->used) continue;
        if (s->kind == S_SCREEN && s->img && XShmGetImage(g_x, s->win, s->img, 0, 0, AllPlanes)) { for (uint32_t y = 0; y < s->h; y++) memcpy(s->px + (size_t)y * s->w * 4, s->img->data + (size_t)y * (size_t)s->img->bytes_per_line, (size_t)s->w * 4); if (s->cursor) cursor_into(s); s->state = 1; s->frames++; }
        else if (s->kind == S_WINDOW) {
            XWindowAttributes a; if (!XGetWindowAttributes(g_x, s->win, &a)) { s->state = 2; continue; }
            XImage *im = XGetImage(g_x, s->win, 0, 0, (unsigned)a.width, (unsigned)a.height, AllPlanes, ZPixmap); if (!im) continue;
            if ((uint32_t)a.width != s->w || (uint32_t)a.height != s->h) { s->w = (uint32_t)a.width; s->h = (uint32_t)a.height; free(s->px); s->px = malloc((size_t)s->w * s->h * 4); }
            for (uint32_t y = 0; y < s->h; y++) memcpy(s->px + (size_t)y * s->w * 4, im->data + (size_t)y * (size_t)im->bytes_per_line, (size_t)s->w * 4);
            XDestroyImage(im); s->state = 1; s->frames++;
        } else if (s->kind == S_PATTERN) {
            static const uint32_t bars[8] = { 0xc0c0c0, 0xc0c000, 0x00c0c0, 0x00c000, 0xc000c0, 0xc00000, 0x0000c0, 0x202020 }; uint32_t t = s->frames * 4 % s->w;
            for (uint32_t y = 0; y < s->h; y++) for (uint32_t x = 0; x < s->w; x++) ((uint32_t *)s->px)[y * s->w + x] = y > s->h * 3 / 4 ? (((x + t) / 20 + y / 20) & 1 ? 0xffffff : 0x101010) : bars[x * 8 / s->w];
            s->state = 1; s->frames++;
        }
    }
}

// --- compositor ---
static uint32_t g_cw, g_ch; static uint8_t *g_canvas[2];
int32_t bobs_canvas(uint32_t w, uint32_t h) { if (w < 16 || h < 16 || w > 8192 || h > 8192) return fail("canvas size is out of range"); if (w == g_cw && h == g_ch) return 0; for (int i = 0; i < 2; i++) { free(g_canvas[i]); g_canvas[i] = calloc((size_t)w * h, 4); } g_cw = w; g_ch = h; return 0; }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
int32_t bobs_compose(uint32_t t, const bobs_layer *l, size_t n) {
    uint8_t *cv = g_canvas[t & 1]; if (!cv) return fail("no canvas");
    memset(cv, 0, (size_t)g_cw * g_ch * 4);
    for (size_t i = 0; i < n; i++, l++) {
        bool solid = l->flags & (BOBS_SOLID | BOBS_RING); const Src *s = solid ? NULL : (l->tex && l->tex <= MAX_SRC && S[l->tex].used && S[l->tex].px) ? &S[l->tex] : NULL;
        if ((!solid && !s) || l->w <= 0 || l->h <= 0) continue;
        float hw = l->w / 2, hh = l->h / 2, ex = fabsf(l->cos) * hw + fabsf(l->sin) * hh + 1, ey = fabsf(l->sin) * hw + fabsf(l->cos) * hh + 1, rad = fminf(l->radius, fminf(hw, hh));
        int x0 = (int)clampf(floorf(l->cx - ex), 0, g_cw), x1 = (int)clampf(ceilf(l->cx + ex), 0, g_cw), y0 = (int)clampf(floorf(l->cy - ey), 0, g_ch), y1 = (int)clampf(ceilf(l->cy + ey), 0, g_ch);
        int key = !s ? 0 : l->flags & BOBS_KEY_GREEN ? 1 : l->flags & BOBS_KEY_BLUE ? 2 : 0; bool fast = s && !key && !(l->flags >> 8) && s->opaque && l->sin == 0 && l->cos == 1 && l->a >= 1 && rad <= 0 && !(l->flags & BOBS_RING); uint32_t tint[4] = { (uint32_t)(l->b * 256), (uint32_t)(l->g * 256), (uint32_t)(l->r * 256), 256 };
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
            float px = x + 0.5f - l->cx, py = y + 0.5f - l->cy, qx = px * l->cos + py * l->sin, qy = -px * l->sin + py * l->cos, cov = 1;
            if (fast) { if (fabsf(qx) > hw || fabsf(qy) > hh) continue; }
            else { float dx = fabsf(qx) - hw + rad, dy = fabsf(qy) - hh + rad, sd = hypotf(fmaxf(dx, 0), fmaxf(dy, 0)) + fminf(fmaxf(dx, dy), 0) - rad; cov = clampf(0.5f - sd, 0, 1); if (l->flags & BOBS_RING) cov *= clampf(sd + fmaxf(l->stroke, 0.5f) + 0.5f, 0, 1); if (cov <= 0) continue; }
            uint8_t c[4] = { 255, 255, 255, 255 };
            if (s) { float u = l->u0 + (l->u1 - l->u0) * (qx / l->w + 0.5f), v = l->v0 + (l->v1 - l->v0) * (qy / l->h + 0.5f); int sx = (int)clampf(u * s->w, 0, s->w - 1), sy = (int)clampf(v * s->h, 0, s->h - 1); memcpy(c, s->px + ((size_t)sy * s->w + (size_t)sx) * 4, 4); if (s->opaque) c[3] = 255; }
            if (key) { int kc = key == 2 ? 0 : 1, m = c[2] > c[key == 2 ? 1 : 0] ? c[2] : c[key == 2 ? 1 : 0]; float z = 0.42f - 0.40f * l->stroke, q = clampf(((c[kc] - m) / 255.0f - z) / 0.16f, 0, 1); c[3] = (uint8_t)(c[3] * (1 - q * q * (3 - 2 * q))); if (c[kc] > m) c[kc] = (uint8_t)m; }
            if (l->flags >> 8 && !solid) { float lt = (float)(int8_t)(l->flags >> 8) / 127, ct = 1 + (float)(int8_t)(l->flags >> 16) / 127, cl = 1 + (float)(int8_t)(l->flags >> 24) / 127, lum = c[2] * 0.2126f + c[1] * 0.7152f + c[0] * 0.0722f;
                for (int k = 0; k < 3; k++) c[k] = (uint8_t)clampf((lum + (c[k] - lum) * cl - 127.5f) * ct + 127.5f + lt * 127.5f, 0, 255); }
            uint8_t *d = cv + ((size_t)y * g_cw + (size_t)x) * 4; uint32_t a = (uint32_t)(c[3] * l->a * cov * 256 / 255);
            for (int k = 0; k < 3; k++) d[k] = (uint8_t)(((c[k] * tint[k] >> 8) * a + d[k] * (256 - a)) >> 8);
        }
    }
    return 0;
}
static struct { uint8_t *px; uint32_t w, h; uint64_t seq; } P[2]; static pthread_mutex_t g_plock = PTHREAD_MUTEX_INITIALIZER;
void bobs_preview_post(uint32_t t, uint32_t w, uint32_t h) {
    t &= 1; if (!g_canvas[t] || w < 2 || h < 2) return;
    pthread_mutex_lock(&g_plock);
    if (P[t].w != w || P[t].h != h) { free(P[t].px); P[t].px = malloc((size_t)w * h * 4); P[t].w = w; P[t].h = h; }
    uint32_t *d = (uint32_t *)P[t].px; const uint32_t *c = (uint32_t *)g_canvas[t];
    for (uint32_t y = 0; y < h; y++) { const uint32_t *r = c + (size_t)(y * (uint64_t)g_ch / h) * g_cw; for (uint32_t x = 0; x < w; x++) *d++ = r[x * (uint64_t)g_cw / w] | 0xff000000u; }
    P[t].seq++; pthread_mutex_unlock(&g_plock);
}
uint64_t bobs_preview_take(uint32_t t, uint64_t seen, uint8_t *out, size_t cap, uint32_t *w, uint32_t *h) {
    t &= 1; pthread_mutex_lock(&g_plock); size_t need = (size_t)P[t].w * P[t].h * 4; *w = P[t].w; *h = P[t].h; uint64_t got = seen;
    if (P[t].px && P[t].seq != seen && need <= cap) { memcpy(out, P[t].px, need); got = P[t].seq; } pthread_mutex_unlock(&g_plock); return got;
}

// --- audio: synthetic inputs so mixing, metering and A/V sync can be tested ---
static struct { bool used, loop; int64_t t0; uint64_t done; } In[17];
uint32_t bobs_ain_open(uint32_t loop, const uint8_t *id, size_t n) { (void)id; (void)n; for (uint32_t i = 1; i < 17; i++) if (!In[i].used) { In[i].used = true; In[i].loop = loop; In[i].t0 = bobs_now(); In[i].done = 0; return i; } return 0; }
size_t bobs_ain_read(uint32_t h, float *out, size_t cap) {
    if (!h || h > 16 || !In[h].used) return 0;
    uint64_t due = (uint64_t)((double)(bobs_now() - In[h].t0) * 48e-6), n = due - In[h].done; if (n * 2 > cap) n = cap / 2;
    for (uint64_t i = 0; i < n; i++) { uint64_t k = In[h].done + i; double t = (double)k / 48000; float v = In[h].loop ? (k % 48000 < 4800 ? 0.5f * (float)sin(6.283185307 * 1000 * t) : 0.0f) : (float)(0.12 * sin(6.283185307 * 220 * t) * (0.6 + 0.4 * sin(6.283185307 * 0.7 * t))); out[i * 2] = out[i * 2 + 1] = v; }
    In[h].done += n; return n * 2;
}
void bobs_ain_close(uint32_t h) { if (h && h <= 16) In[h].used = false; }
int32_t bobs_aout_open(void) { return 0; } void bobs_aout_write(const float *p, size_t n) { (void)p; (void)n; } void bobs_aout_close(void) {}

// --- TLS through OpenSSL ---
static SSL_CTX *g_tc; static SSL *g_ts; static int g_tf = -1;
void bobs_tls_close(void) { if (g_ts) { SSL_shutdown(g_ts); SSL_free(g_ts); g_ts = NULL; } if (g_tf >= 0) close(g_tf); g_tf = -1; }
int32_t bobs_tls_open(const uint8_t *host, size_t n, uint32_t port, uint32_t ms) {
    bobs_tls_close(); signal(SIGPIPE, SIG_IGN); char *h = cstr(host, n), svc[8]; snprintf(svc, 8, "%u", port); struct addrinfo hint = { .ai_socktype = SOCK_STREAM }, *a = NULL;
    if (!g_tc) { g_tc = SSL_CTX_new(TLS_client_method()); SSL_CTX_set_default_verify_paths(g_tc); SSL_CTX_set_verify(g_tc, SSL_VERIFY_PEER, NULL); }
    if (getaddrinfo(h, svc, &hint, &a)) { free(h); return fail("no address for that server"); }
    for (struct addrinfo *i = a; i && g_tf < 0; i = i->ai_next) { int f = socket(i->ai_family, SOCK_STREAM, 0); struct timeval tv = { ms / 1000, 0 }; setsockopt(f, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); setsockopt(f, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); if (!connect(f, i->ai_addr, i->ai_addrlen)) g_tf = f; else close(f); }
    freeaddrinfo(a); if (g_tf < 0) { free(h); return fail("the server did not answer"); }
    g_ts = SSL_new(g_tc); SSL_set_fd(g_ts, g_tf); SSL_set_tlsext_host_name(g_ts, h); SSL_set1_host(g_ts, h); free(h);
    if (SSL_connect(g_ts) != 1) { long v = SSL_get_verify_result(g_ts); bobs_tls_close(); fail(v == X509_V_ERR_HOSTNAME_MISMATCH ? "the server's certificate is for another host" : v ? "the server's certificate is not trusted" : "TLS handshake failed"); return v ? -2 : -1; }
    return 0;
}
int32_t bobs_tls_send(const uint8_t *p, size_t n) { while (n) { int k = g_ts ? SSL_write(g_ts, p, (int)n) : -1; if (k <= 0) return fail("the connection was lost"); p += k; n -= (size_t)k; } return 0; }
int64_t bobs_tls_recv(uint8_t *out, size_t cap, uint32_t ms) {
    if (!g_ts) return -1;
    if (!SSL_pending(g_ts)) { struct pollfd q = { g_tf, POLLIN, 0 }; if (poll(&q, 1, (int)ms) == 0) return 0; }
    int k = SSL_read(g_ts, out, (int)cap); if (k > 0) return k; if (SSL_get_error(g_ts, k) == SSL_ERROR_WANT_READ) return 0; fail("the server closed the connection"); return -1;
}

// --- encoders ---
#define FRAMES 8
typedef struct Pkt { struct Pkt *next; bobs_pkt i; uint8_t d[]; } Pkt; typedef struct Q { Pkt *h, *t; } Q;
static void push(Q *q, const uint8_t *d, int n, int64_t pts, int64_t dts, bool key) { Pkt *p = malloc(sizeof *p + (size_t)n); p->next = NULL; p->i = (bobs_pkt){ pts, dts, (uint32_t)n, key ? 1u : 0u }; memcpy(p->d, d, (size_t)n); if (q->t) q->t->next = p; else q->h = p; q->t = p; }
static int32_t give(Q *q, uint8_t *out, size_t cap, bobs_pkt *k) { *k = q->h->i; if (k->size > cap) return -7; Pkt *p = q->h; memcpy(out, p->d, p->i.size); q->h = p->next; if (!q->h) q->t = NULL; free(p); return 1; }
static pthread_mutex_t L = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t C = PTHREAD_COND_INITIALIZER;
static AVCodecContext *VC, *AC; static AVFrame *VF[FRAMES], *AF; static int64_t VT[FRAMES]; static uint32_t vin, vout; static bool veos, vdone, adone; static Q VQ, AQ; static AVPacket *VP, *AP;
static Fault vfault; static Dump vdump; static Log vlog; static bobs_venc_stats vst; static char vname[64]; static uint8_t vhead[1024]; static size_t vhead_n; static struct { uint32_t w, h, fn, fd, kbps, gop; } VO; static bool vchanged;
static bool faulty(int kind) { return vfault.kind == kind && (!vfault.late || vst.fed >= FAULT_LATE); }
static bool venc_new(const char *profile) {
    const AVCodec *c = avcodec_find_encoder_by_name("libx264"); if (!c) { fail("libx264 is missing"); return false; }
    VC = avcodec_alloc_context3(c); VC->width = (int)(VO.w & ~1u); VC->height = (int)(VO.h & ~1u); VC->time_base = (AVRational){ 1, 1000000000 }; VC->framerate = (AVRational){ (int)VO.fn, (int)VO.fd }; VC->pix_fmt = AV_PIX_FMT_NV12; VC->bit_rate = VO.kbps * 1000LL; VC->gop_size = (int)VO.gop; VC->max_b_frames = 0; VC->thread_count = 1;
    VC->color_range = AVCOL_RANGE_MPEG; VC->colorspace = AVCOL_SPC_BT709; VC->color_primaries = AVCOL_PRI_BT709; VC->color_trc = AVCOL_TRC_BT709; // SPS and PPS go inside the video, as hardware encoders do
    av_opt_set(VC->priv_data, "preset", "ultrafast", 0); av_opt_set(VC->priv_data, "tune", "zerolatency", 0); av_opt_set(VC->priv_data, "forced-idr", "1", 0); if (profile) av_opt_set(VC->priv_data, "x264-params", profile, 0);
    if (avcodec_open2(VC, c, NULL) < 0) { avcodec_free_context(&VC); fail("x264 refused this format"); return false; }
    return true;
}
int32_t bobs_venc_open(int32_t e, uint32_t w, uint32_t h, uint32_t fn, uint32_t fd, uint32_t kbps, uint32_t gop) {
    if (VC) return fail("the video encoder is already running");
    bool bad = fault_extra() && e <= 0; Fault none = { 0 }; vfault = bad || fault_read().all ? fault_read() : none; if (e > (fault_extra() ? 1 : 0)) return fail("no such encoder");
    memset(&vst, 0, sizeof vst); memset(&vlog, 0, sizeof vlog); vhead_n = 0; vchanged = false; snprintf(vname, sizeof vname, "%s", bad ? FAULT_NAME : "x264 (development)");
    VO.w = w; VO.h = h; VO.fn = fn; VO.fd = fd; VO.kbps = kbps; VO.gop = gop;
    if (!venc_new(NULL)) return -1;
    for (int i = 0; i < FRAMES; i++) { VF[i] = av_frame_alloc(); VF[i]->format = AV_PIX_FMT_NV12; VF[i]->width = VC->width; VF[i]->height = VC->height; av_frame_get_buffer(VF[i], 0); }
    VP = av_packet_alloc(); vin = vout = 0; veos = vdone = false; dump_open(&vdump, vname, w, h); return 0;
}
int32_t bobs_venc_submit(int64_t pts) {
    if (!VC || !g_canvas[0]) return fail("the encoder is not running");
    pthread_mutex_lock(&L); bool full = vin - vout >= FRAMES; vst.in++; pthread_mutex_unlock(&L); if (full) return 1;
    AVFrame *f = VF[vin % FRAMES]; av_frame_make_writable(f); int w = f->width, h = f->height; const uint8_t *c = g_canvas[0];
    for (int y = 0; y < h; y++) { uint8_t *d = f->data[0] + y * f->linesize[0]; const uint8_t *r = c + (size_t)((uint64_t)y * g_ch / (unsigned)h) * g_cw * 4; for (int x = 0; x < w; x++) { const uint8_t *p = r + (size_t)((uint64_t)x * g_cw / (unsigned)w) * 4; d[x] = (uint8_t)((47 * p[2] + 157 * p[1] + 16 * p[0] + 4224) >> 8); } }
    for (int y = 0; y < h / 2; y++) { uint8_t *d = f->data[1] + y * f->linesize[1]; const uint8_t *r = c + (size_t)((uint64_t)y * 2 * g_ch / (unsigned)h) * g_cw * 4; for (int x = 0; x < w / 2; x++) { const uint8_t *p = r + (size_t)((uint64_t)x * 2 * g_cw / (unsigned)w) * 4; d[x * 2] = (uint8_t)((-26 * p[2] - 87 * p[1] + 112 * p[0] + 32896) >> 8); d[x * 2 + 1] = (uint8_t)((112 * p[2] - 102 * p[1] - 10 * p[0] + 32896) >> 8); } }
    VT[vin % FRAMES] = pts; pthread_mutex_lock(&L); vin++; pthread_cond_signal(&C); pthread_mutex_unlock(&L); return 0;
}
static volatile bool g_force_key;
void bobs_venc_key(void) { g_force_key = true; }
void bobs_venc_eos(void) { pthread_mutex_lock(&L); veos = true; pthread_cond_signal(&C); pthread_mutex_unlock(&L); }
static void vdrain(void) {
    while (avcodec_receive_packet(VC, VP) >= 0) {
        bool key = VP->flags & AV_PKT_FLAG_KEY; int n = VP->size; av_packet_make_writable(VP);
        if (!vhead_n) { size_t end, from; for (size_t at = 0; (from = nal_next(VP->data, (size_t)n, at, &end)) < (size_t)n; at = end) { int t = VP->data[from] & 31; if ((t == 7 || t == 8) && vhead_n + 4 + end - from < sizeof vhead) { memcpy(vhead + vhead_n, (uint8_t[]){ 0, 0, 0, 1 }, 4); memcpy(vhead + vhead_n + 4, VP->data + from, end - from); vhead_n += 4 + end - from; } } dump_header(&vdump, vhead, vhead_n); }
        dump_packet(&vdump, VP->data, (size_t)n, VP->pts, key);
        if (faulty(FAULT_SILENT)) { av_packet_unref(VP); continue; }
        if (faulty(FAULT_NOKEY)) key = false;
        if (faulty(FAULT_BARE)) n = (int)nal_strip(VP->data, (size_t)n);
        if (n) { push(&VQ, VP->data, n, VP->pts, VP->dts, key); VQ.t->i.flags |= vchanged ? 2u : 0u; vchanged = false; vst.out++; vst.marked += key; }
        av_packet_unref(VP);
    }
}
int32_t bobs_venc_take(uint8_t *out, size_t cap, bobs_pkt *k, uint32_t wait_ms) {
    if (!VC) return 2;
    for (;;) {
        if (VQ.h) return give(&VQ, out, cap, k);
        if (vdone) return 2;
        pthread_mutex_lock(&L);
        if (vin == vout && !veos) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_nsec += wait_ms * 1000000L; t.tv_sec += t.tv_nsec / 1000000000L; t.tv_nsec %= 1000000000L; pthread_cond_timedwait(&C, &L, &t); }
        bool have = vin != vout, end = veos; pthread_mutex_unlock(&L);
        if (have) { AVFrame *f = VF[vout % FRAMES]; if (faulty(FAULT_BLACK)) { memset(f->data[0], 16, (size_t)f->linesize[0] * (size_t)f->height); memset(f->data[1], 128, (size_t)f->linesize[1] * (size_t)f->height / 2); }
            if (vfault.kind == FAULT_CHANGE && vst.fed == FAULT_LATE + 15) { avcodec_send_frame(VC, NULL); vdrain(); avcodec_free_context(&VC); venc_new("cabac=0:ref=2"); vhead_n = 0; vst.changes++; vchanged = true; }
            f->pts = VT[vout % FRAMES]; f->pict_type = g_force_key && !faulty(FAULT_NOKEY) ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE; g_force_key = false; if (avcodec_send_frame(VC, f) < 0) { vst.rejected++; log_add(&vlog, "x264 refused a picture"); } else vst.fed++; pthread_mutex_lock(&L); vout++; pthread_mutex_unlock(&L); vdrain(); }
        else if (end) { avcodec_send_frame(VC, NULL); vdrain(); vdone = true; }
        else return 0;
    }
}
size_t bobs_venc_header(uint8_t *out, size_t cap) { return faulty(FAULT_HEADER) ? copy_out((const char *)OTHER_HEADER, sizeof OTHER_HEADER, out, cap) : copy_out((char *)vhead, vhead_n, out, cap); }
size_t bobs_venc_name(uint8_t *out, size_t cap) { return copy_out(vname, strlen(vname), out, cap); }
void bobs_venc_stats_read(bobs_venc_stats *o) { *o = vst; }
size_t bobs_venc_log(uint8_t *out, size_t cap) { return copy_out(vlog.text, strlen(vlog.text), out, cap); }
static AVCodecContext *DC; static AVFrame *DF; static int dw, dh;
void bobs_vdec_close(void) { avcodec_free_context(&DC); av_frame_free(&DF); }
int32_t bobs_vdec_open(uint32_t w, uint32_t h) {
    bobs_vdec_close(); const AVCodec *c = avcodec_find_decoder(AV_CODEC_ID_H264); if (!c) return fail("no H.264 decoder"); av_log_set_level(AV_LOG_QUIET);
    DC = avcodec_alloc_context3(c); DC->thread_count = 1; DC->flags |= AV_CODEC_FLAG_LOW_DELAY; DC->pkt_timebase = (AVRational){ 1, 1000000000 }; dw = (int)(w & ~1u); dh = (int)(h & ~1u); DF = av_frame_alloc(); return avcodec_open2(DC, c, NULL) < 0 ? fail("H.264 decoder") : 0;
}
int32_t bobs_vdec_push(const uint8_t *d, size_t n, int64_t pts) {
    if (!DC) return -1;
    if (!n) return avcodec_send_packet(DC, NULL) < 0 ? fail("Decoding") : 0;
    AVPacket *p = av_packet_alloc(); av_new_packet(p, (int)n); memcpy(p->data, d, n); p->pts = pts; int e = avcodec_send_packet(DC, p); av_packet_free(&p); return e < 0 ? fail("Decoding failed (%d)", e) : 0;
}
int32_t bobs_vdec_take(uint8_t *o, size_t cap, int64_t *pts) {
    if (!DC || avcodec_receive_frame(DC, DF) < 0) return 0;
    *pts = DF->pts; int w = DF->width, h = DF->height; bool ok = w == dw && h == dh && (size_t)w * (size_t)h * 3 / 2 <= cap && !DF->decode_error_flags && !(DF->flags & AV_FRAME_FLAG_CORRUPT);
    if (ok) { for (int y = 0; y < h; y++) memcpy(o + y * w, DF->data[0] + y * DF->linesize[0], (size_t)w); for (int y = 0; y < h / 2; y++) for (int x = 0; x < w / 2; x++) { o[w * h + y * w + x * 2] = DF->data[1][y * DF->linesize[1] + x]; o[w * h + y * w + x * 2 + 1] = DF->data[2][y * DF->linesize[2] + x]; } }
    av_frame_unref(DF); return ok ? 1 : 2;
}
int32_t bobs_aenc_open(uint32_t kbps) {
    const AVCodec *c = avcodec_find_encoder(AV_CODEC_ID_AAC); AC = avcodec_alloc_context3(c); AC->sample_rate = 48000; AC->sample_fmt = AV_SAMPLE_FMT_FLTP; av_channel_layout_default(&AC->ch_layout, 2); AC->bit_rate = kbps * 1000LL; AC->time_base = (AVRational){ 1, 48000 }; AC->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (avcodec_open2(AC, c, NULL) < 0) return fail("AAC encoder");
    AF = av_frame_alloc(); AF->format = AV_SAMPLE_FMT_FLTP; AF->nb_samples = 1024; av_channel_layout_copy(&AF->ch_layout, &AC->ch_layout); av_frame_get_buffer(AF, 0); AP = av_packet_alloc(); adone = false; return 0;
}
static int64_t a_first = -1;
static void adrain(void) { while (avcodec_receive_packet(AC, AP) >= 0) { int64_t t = a_first + (AP->pts + 1024) * 1000000000LL / 48000; push(&AQ, AP->data, AP->size, t, t, true); av_packet_unref(AP); } }
int32_t bobs_aenc_push(const float *pcm, size_t n, int64_t pts) {
    static int64_t k; if (!AC || n < 2048) return -1; pthread_mutex_lock(&L); if (AC->frame_num == 0) { a_first = pts; k = 0; }
    av_frame_make_writable(AF); for (int i = 0; i < 1024; i++) { ((float *)AF->data[0])[i] = pcm[i * 2]; ((float *)AF->data[1])[i] = pcm[i * 2 + 1]; } AF->pts = k; k += 1024; avcodec_send_frame(AC, AF); adrain(); pthread_mutex_unlock(&L); return 0;
}
void bobs_aenc_eos(void) { if (!AC) return; pthread_mutex_lock(&L); avcodec_send_frame(AC, NULL); adrain(); adone = true; pthread_mutex_unlock(&L); }
int32_t bobs_aenc_take(uint8_t *out, size_t cap, bobs_pkt *k) { if (!AC) return 2; pthread_mutex_lock(&L); int32_t r = AQ.h ? give(&AQ, out, cap, k) : adone ? 2 : 0; pthread_mutex_unlock(&L); return r; }
size_t bobs_aenc_header(uint8_t *out, size_t cap) { return AC ? copy_out((char *)AC->extradata, (size_t)AC->extradata_size, out, cap) : 0; }
void bobs_enc_close(void) { dump_close(&vdump); bobs_pkt k; uint8_t b[1]; (void)b; (void)k; avcodec_free_context(&VC); avcodec_free_context(&AC); for (int i = 0; i < FRAMES; i++) av_frame_free(&VF[i]); av_frame_free(&AF); av_packet_free(&VP); av_packet_free(&AP); while (VQ.h) { Pkt *p = VQ.h; VQ.h = p->next; free(p); } VQ.t = NULL; while (AQ.h) { Pkt *p = AQ.h; AQ.h = p->next; free(p); } AQ.t = NULL; }
void bobs_close(void) { for (uint32_t i = 1; i <= MAX_SRC; i++) bobs_src_close(i); }
