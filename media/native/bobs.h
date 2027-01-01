// C host for Bloodstream: only what needs COM, the GPU, codecs or audio endpoints. No policy lives here.
// Strings are UTF-8 (pointer, length). Functions returning int32_t give 0 on success and a negative code on
// failure, with a readable reason in bobs_error(). Times are nanoseconds on the bobs_now() clock.
//
// Threads: "engine" functions run on one thread. "any" functions are safe everywhere. "writer" functions run on
// the one thread that drains the encoders.
#ifndef BOBS_H
#define BOBS_H
#include <stddef.h>
#include <stdint.h>

// Mirrors studio.Layer.
typedef struct bobs_layer {
    uint32_t tex, flags;
    float cx, cy, w, h, cos, sin, u0, v0, u1, v1, r, g, b, a, radius, stroke;
} bobs_layer;
enum { BOBS_SOLID = 1, BOBS_RING = 2, BOBS_KEY_GREEN = 4, BOBS_KEY_BLUE = 8 }; // keys: stroke is the strength, 0..1. The upper three bytes are signed: light, contrast and color, 127 for 1

enum { BOBS_LIST_MONITORS = 0, BOBS_LIST_WINDOWS, BOBS_LIST_WEBCAMS, BOBS_LIST_MICS, BOBS_LIST_SPEAKERS, BOBS_LIST_ENCODERS, BOBS_LIST_GPU, BOBS_LIST_CPU, BOBS_LIST_FONTS };

typedef struct bobs_input { float x, y; uint32_t buttons; uint32_t keys[8]; } bobs_input; // keys: one bit per virtual key
typedef struct bobs_stats { int64_t cpu_ns; uint64_t rss, disk_free; uint32_t cpus, pad; } bobs_stats;
typedef struct bobs_src { uint32_t w, h, state, frames; } bobs_src; // state: 0 waiting, 1 live, 2 lost
typedef struct bobs_pkt { int64_t pts, dts; uint32_t size, flags; } bobs_pkt; // flags: 1 the driver calls it a key frame, 2 the output format changed just before
typedef struct bobs_venc_stats { // since the encoder opened
    uint64_t in, fed, rejected, lost, out, marked, reordered, changes; // frames submitted, accepted and refused by the encoder, lost on the way to it; packets, marked as key, out of order; format changes
} bobs_venc_stats;
typedef struct bobs_check { uint32_t w, h, frames, black, sound; int32_t error; int64_t length; } bobs_check; // error: an HRESULT; sound: samples read; length in ns

// --- any thread ---
int64_t  bobs_now(void);
void     bobs_wait_until(int64_t ns);                         // sleeps with sub-millisecond precision
size_t   bobs_error(uint8_t *out, size_t cap);
size_t   bobs_list(uint32_t what, uint8_t *out, size_t cap);  // lines of "id\tname\tx\ty\tw\th"; returns bytes needed
void     bobs_stats_read(const uint8_t *dir, size_t n, bobs_stats *out);
void     bobs_input_read(bobs_input *out);                    // desktop pixels; letters only while Ctrl, Alt or Windows is held down
int32_t  bobs_secret_set(const uint8_t *name, size_t nn, const uint8_t *val, size_t vn); // vn 0 deletes
size_t   bobs_secret_get(const uint8_t *name, size_t nn, uint8_t *out, size_t cap);
size_t   bobs_pick(uint32_t kind, const uint8_t *title, size_t n, uint8_t *out, size_t cap); // file dialog on the calling thread; kind 0 image, 1 video, 2 folder; 0 when cancelled
void     bobs_reveal(const uint8_t *path, size_t n);          // opens a folder in Explorer, or the folder of a file with the file selected
void     bobs_launch(const uint8_t *path, size_t n);          // opens a recording in the program chosen for it
int32_t  bobs_file_check(const uint8_t *path, size_t n, uint32_t all, bobs_check *out); // decodes a recording as Windows players do: all of it, or its start and end; -2 when that is not possible here
void     bobs_console(void);                                   // lets a windowed program print to the console it was started from
void     bobs_alert(const uint8_t *text, size_t n);            // a message box, for errors before there is a window
int32_t  bobs_only_one(void);                                 // 0 when the studio already runs for this user; shows its window
int32_t  bobs_hotkey_free(uint32_t mods, uint32_t vk);        // 0 when another program or Windows has this shortcut; mods: 1 Ctrl, 2 Alt, 4 Shift
void     bobs_cloak(uint32_t on);                            // keeps this program's windows out of screen captures
uint64_t bobs_preview_take(uint32_t target, uint64_t seen, uint8_t *out, size_t cap, uint32_t *w, uint32_t *h); // newest frame number, or `seen`

// --- engine ---
int32_t  bobs_open(uint32_t force_software);
void     bobs_close(void);                                    // open and close may repeat
int32_t  bobs_gpu_ok(void);                                   // 0 once the graphics driver has reset or was removed
uint32_t bobs_src_monitor(const uint8_t *id, size_t n, uint32_t cursor); // 0 on failure
uint32_t bobs_src_window(uint64_t hwnd, uint32_t cursor);
uint32_t bobs_src_webcam(const uint8_t *id, size_t n);
uint32_t bobs_src_media(const uint8_t *path, size_t n, uint32_t looped);
uint32_t bobs_src_image(const uint8_t *path, size_t n);
uint32_t bobs_src_text(const uint8_t *s, size_t n, const uint8_t *font, size_t fn, uint32_t px, uint32_t rgba, uint32_t line_px, uint32_t line_rgba); // line: a border around the letters, up to 24 pixels
uint32_t bobs_src_pixels(const uint8_t *bgra, size_t n, uint32_t w, uint32_t h); // straight alpha
void     bobs_src_info(uint32_t id, bobs_src *out);
size_t   bobs_src_sound(uint32_t id, float *out, size_t cap);  // sound of a video file that is due by now; interleaved stereo 48 kHz floats
void     bobs_src_close(uint32_t id);
int32_t  bobs_canvas(uint32_t w, uint32_t h);
void     bobs_pump(void);                                     // pulls the newest frame of every live source
int32_t  bobs_compose(uint32_t target, const bobs_layer *layers, size_t n); // target 0 program, 1 preview
void     bobs_preview_post(uint32_t target, uint32_t w, uint32_t h);

uint32_t bobs_ain_open(uint32_t loopback, const uint8_t *id, size_t n);
size_t   bobs_ain_read(uint32_t h, float *out, size_t cap_floats); // interleaved stereo 48 kHz; returns floats
void     bobs_ain_close(uint32_t h);
int32_t  bobs_aout_open(void);                                // monitoring output
void     bobs_aout_write(const float *pcm, size_t floats);
void     bobs_aout_close(void);

int32_t  bobs_venc_open(int32_t encoder, uint32_t w, uint32_t h, uint32_t fps_num, uint32_t fps_den, uint32_t kbps, uint32_t gop); // encoder: row of LIST_ENCODERS; opens that one or fails
int32_t  bobs_venc_submit(int64_t pts);                       // program canvas; 1 when the queue is full (frame dropped)
void     bobs_venc_key(void);                                 // any thread: asks for a key frame; drivers may ignore it
void     bobs_venc_eos(void);
void     bobs_venc_stats_read(bobs_venc_stats *out);           // any thread
size_t   bobs_venc_log(uint8_t *out, size_t cap);             // what failed inside the encoder so far, with its HRESULTs; empty when nothing did
// A decoder to look at what an encoder made. It knows nothing about the encoder.
int32_t  bobs_vdec_open(uint32_t w, uint32_t h);              // fails when Windows has no decoder for this size
int32_t  bobs_vdec_push(const uint8_t *annexb, size_t n, int64_t pts); // one access unit; n 0 asks for what is left
int32_t  bobs_vdec_take(uint8_t *nv12, size_t cap, int64_t *pts); // 1 picture of the size asked for, 2 one of another size, 0 none
void     bobs_vdec_close(void);
int32_t  bobs_aenc_open(uint32_t kbps);
int32_t  bobs_aenc_push(const float *pcm, size_t floats, int64_t pts); // 1024 stereo frames
void     bobs_aenc_eos(void);

// --- uplink: one TLS connection (the operating system's TLS stack, certificate and host name checked) ---
int32_t  bobs_tls_open(const uint8_t *host, size_t n, uint32_t port, uint32_t timeout_ms);
int32_t  bobs_tls_send(const uint8_t *p, size_t n);
int64_t  bobs_tls_recv(uint8_t *out, size_t cap, uint32_t wait_ms); // bytes; 0 nothing yet, -1 closed or failed
void     bobs_tls_close(void);

// --- writer ---
int32_t  bobs_venc_take(uint8_t *out, size_t cap, bobs_pkt *pkt, uint32_t wait_ms); // 1 packet, 0 nothing yet, 2 end, -7 buffer too small (pkt->size)
int32_t  bobs_aenc_take(uint8_t *out, size_t cap, bobs_pkt *pkt);
size_t   bobs_venc_header(uint8_t *out, size_t cap);          // Annex B SPS and PPS as the encoder describes them; may be missing or wrong
size_t   bobs_aenc_header(uint8_t *out, size_t cap);          // AudioSpecificConfig
size_t   bobs_venc_name(uint8_t *out, size_t cap);
void     bobs_enc_close(void);                                // after both streams ended
#endif
