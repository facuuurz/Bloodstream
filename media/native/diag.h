// Shared by both hosts: faults that tests ask for, and copies of what the encoder delivers.
//
// BLOOD_OBS_FAULT=KIND[,all][,late] makes an encoder misbehave the way a bad driver does. Tests only.
//   header  describes the stream with the header of another one
//   nokey   never marks key frames and ignores requests for one
//   black   encodes black pictures
//   silent  takes frames and delivers nothing
//   bare    leaves SPS and PPS out of the video, so that only the header has them
//   change  switches to another SPS and PPS after a while (Linux host only)
// The fault belongs to an extra encoder at the top of the list; with `all` every encoder has it. With `late` it
// starts after 90 frames, when the trial before a recording is long over.
//
// BLOOD_OBS_DUMP=FOLDER keeps the raw H.264, the header of the media type and a list of packets per encoder run.
#ifndef BOBS_DIAG_H
#define BOBS_DIAG_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum { FAULT_NONE, FAULT_HEADER, FAULT_NOKEY, FAULT_BLACK, FAULT_SILENT, FAULT_BARE, FAULT_CHANGE };
#define FAULT_LATE 90u
#define FAULT_NAME "Faulty encoder (test)"
typedef struct Fault { int kind; bool all, late; } Fault;

static Fault fault_read(void) {
    static const char *const names[] = { "", "header", "nokey", "black", "silent", "bare", "change" };
    const char *s = getenv("BLOOD_OBS_FAULT"); Fault f = { 0 };
    if (!s || !*s) return f;
    size_t n = strcspn(s, ",");
    for (int i = 1; i < 7; i++) if (strlen(names[i]) == n && !memcmp(s, names[i], n)) f.kind = i;
    f.all = strstr(s, ",all") != NULL; f.late = strstr(s, ",late") != NULL;
    return f;
}
// Whether the encoder with row `at` of the list is the extra, faulty one.
static bool fault_extra(void) { Fault f = fault_read(); return f.kind && !f.all; }

// SPS and PPS of a 640x480 Baseline stream: valid, and wrong for everything recorded here.
static const uint8_t OTHER_HEADER[] = { 0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0xc0, 0x1e, 0xd9, 0x40, 0xa0, 0x3d, 0xb0, 0x11, 0x00, 0x00, 0x03, 0x00, 0x01, 0x00, 0x00, 0x03, 0x00, 0x3c, 0x0f, 0x16, 0x2e, 0x58, 0x00, 0x00, 0x00, 0x01, 0x68, 0xc9, 0x23, 0xc8 };

// The next NAL unit at or after *at: its first byte's offset, or n when there is none. *end is where it stops.
static size_t nal_next(const uint8_t *p, size_t n, size_t at, size_t *end) {
    for (; at + 3 < n; at++) if (!p[at] && !p[at + 1] && p[at + 2] == 1) {
        size_t from = at + 3, k = from;
        while (k + 2 < n && !(p[k] == 0 && p[k + 1] == 0 && p[k + 2] <= 1)) k++;
        *end = k + 2 < n ? k : n;
        return from;
    }
    *end = n;
    return n;
}
// Removes SPS and PPS in place and returns the new size.
static size_t nal_strip(uint8_t *p, size_t n) {
    size_t out = 0, at = 0, end = 0, from; uint8_t *copy = malloc(n ? n : 1);
    if (!copy) return n;
    while ((from = nal_next(p, n, at, &end)) < n) {
        int t = p[from] & 31;
        if (t != 7 && t != 8 && out + 4 + end - from <= n + 4) { static const uint8_t sc[3] = { 0, 0, 1 }; memcpy(copy + out, sc, 3); memcpy(copy + out + 3, p + from, end - from); out += 3 + end - from; }
        at = end;
    }
    memcpy(p, copy, out); free(copy);
    return out;
}

typedef struct Dump { FILE *video, *list; char base[96]; uint32_t n, headers; uint8_t last[1024]; size_t last_n; } Dump;
static FILE *dump_file(const char *base, const char *ext) {
#ifdef _WIN32
    const wchar_t *dir = _wgetenv(L"BLOOD_OBS_DUMP"); wchar_t path[1024];
    if (!dir || !*dir) return NULL;
    CreateDirectoryW(dir, NULL);
    swprintf(path, 1024, L"%ls\\%hs%hs", dir, base, ext);
    return _wfopen(path, L"wb");
#else
    const char *dir = getenv("BLOOD_OBS_DUMP"); char path[1024];
    if (!dir || !*dir) return NULL;
    snprintf(path, sizeof path, "%s/%s%s", dir, base, ext);
    return fopen(path, "wb");
#endif
}
static void dump_close(Dump *d) { if (d->video) fclose(d->video); if (d->list) fclose(d->list); d->video = d->list = NULL; }
static void dump_open(Dump *d, const char *encoder, uint32_t w, uint32_t h) {
    static uint32_t runs; const char *on = getenv("BLOOD_OBS_DUMP");
    dump_close(d); memset(d, 0, sizeof *d);
    if (!on || !*on) return;
    int k = snprintf(d->base, sizeof d->base, "%02u-%ux%u-", ++runs, w, h);
    for (const char *c = encoder; *c && k < 72; c++) d->base[k++] = (*c >= '0' && *c <= '9') || (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') ? *c : '-';
    d->base[k] = 0;
    d->video = dump_file(d->base, ".h264"); d->list = dump_file(d->base, ".txt");
    if (d->list) fprintf(d->list, "packet\tbytes\tpts_ns\tmarked_key\tnal_types\n");
}
static void dump_header(Dump *d, const uint8_t *p, size_t n) {
    char ext[32];
    if (!d->list || !n || (n == d->last_n && !memcmp(p, d->last, n))) return;
    d->last_n = n < sizeof d->last ? n : sizeof d->last; memcpy(d->last, p, d->last_n);
    snprintf(ext, sizeof ext, ".header%u.bin", d->headers++);
    FILE *f = dump_file(d->base, ext);
    if (f) { fwrite(p, 1, n, f); fclose(f); }
    fprintf(d->list, "header\t%zu\n", n);
}
static void dump_packet(Dump *d, const uint8_t *p, size_t n, int64_t pts, bool marked) {
    if (d->video) { fwrite(p, 1, n, d->video); fflush(d->video); }
    if (!d->list) return;
    fprintf(d->list, "%u\t%zu\t%lld\t%d\t", d->n++, n, (long long)pts, marked);
    for (size_t at = 0, end = 0, from; (from = nal_next(p, n, at, &end)) < n; at = end) fprintf(d->list, "%d ", p[from] & 31);
    fprintf(d->list, "\n"); fflush(d->list);
}

// What went wrong inside the encoder, once per kind, in words for the report.
typedef struct Log { char text[768]; char last[8][48]; uint32_t n; } Log;
static bool log_add(Log *l, const char *what) { // false when it was there already
    for (uint32_t i = 0; i < l->n; i++) if (!strncmp(l->last[i], what, 47)) return false;
    if (l->n >= 8) return false;
    snprintf(l->last[l->n++], 48, "%.47s", what);
    size_t k = strlen(l->text); snprintf(l->text + k, sizeof l->text - k, "%s%s", k ? "; " : "", what);
    return true;
}
#endif
