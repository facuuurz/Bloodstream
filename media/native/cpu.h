// Shared by both hosts: what the processor offers, and what this program was built to need.
//
// Everything here runs on any x86-64 processor. Issue #2: a program built for x86-64-v3 stops with
// 0xC000001D on processors without AVX2 and BMI, before it can say why.
#ifndef BOBS_CPU_H
#define BOBS_CPU_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <intrin.h>
static void cpu_id(uint32_t leaf, uint32_t sub, uint32_t r[4]) { __cpuidex((int *)r, (int)leaf, (int)sub); }
#else
#include <cpuid.h>
static void cpu_id(uint32_t leaf, uint32_t sub, uint32_t r[4]) { __cpuid_count(leaf, sub, r[0], r[1], r[2], r[3]); }
#endif
#include <immintrin.h>

// The instruction set of the whole program: the compiler gives C the same -march as Blood.
#if defined(__AVX2__)
#define CPU_BUILD "x86-64-v3"
#elif defined(__SSE4_2__)
#define CPU_BUILD "x86-64-v2"
#else
#define CPU_BUILD "x86-64"
#endif

typedef struct CpuBits { uint32_t c1, d1, b7, cx; uint64_t xcr0; } CpuBits; // CPUID 1 ECX and EDX, 7 EBX, 0x80000001 ECX, XCR0

// AVX needs three things: the processor has it, the system turned on XSAVE, and it saves both XMM and YMM.
static bool cpu_avx(CpuBits b) { return (b.c1 >> 28 & 1) && (b.c1 >> 27 & 1) && (b.xcr0 & 6) == 6; }

// Names of what is usable, separated by spaces. AVX2 and BMI2 are asked separately: neither implies the other.
static void cpu_names(CpuBits b, char *out, size_t cap) {
    bool avx = cpu_avx(b); size_t n = 0;
    const struct { const char *name; bool on; } f[] = {
        { "SSE2", b.d1 >> 26 & 1 }, { "SSE4.2", b.c1 >> 20 & 1 }, { "AVX", avx }, { "AVX2", avx && (b.b7 >> 5 & 1) },
        { "FMA", avx && (b.c1 >> 12 & 1) }, { "BMI1", b.b7 >> 3 & 1 }, { "BMI2", b.b7 >> 8 & 1 }, { "LZCNT", b.cx >> 5 & 1 },
    };
    if (cap) out[0] = 0;
    for (size_t i = 0; i < sizeof f / sizeof *f; i++) if (f[i].on && n < cap) n += (size_t)snprintf(out + n, cap - n, "%s%s", n ? " " : "", f[i].name);
    if ((b.c1 >> 28 & 1) && !avx && n < cap) snprintf(out + n, cap - n, "%sAVX-turned-off-by-the-system", n ? " " : "");
}

__attribute__((target("xsave"))) static uint64_t cpu_xcr0(void) { return (uint64_t)_xgetbv(0); }

static CpuBits cpu_read(void) {
    CpuBits b = { 0 }; uint32_t r[4], top;
    cpu_id(0, 0, r); top = r[0];
    cpu_id(1, 0, r); b.c1 = r[2]; b.d1 = r[3];
    if (top >= 7) { cpu_id(7, 0, r); b.b7 = r[1]; }
    cpu_id(0x80000000u, 0, r);
    if (r[0] >= 0x80000001u) { cpu_id(0x80000001u, 0, r); b.cx = r[2]; }
    if (b.c1 >> 27 & 1) b.xcr0 = cpu_xcr0();
    return b;
}
static void cpu_brand(char out[49]) {
    uint32_t r[4]; memset(out, 0, 49);
    cpu_id(0x80000000u, 0, r);
    if (r[0] < 0x80000004u) { snprintf(out, 49, "x86-64 processor"); return; }
    for (uint32_t i = 0; i < 3; i++) { cpu_id(0x80000002u + i, 0, r); memcpy(out + i * 16, r, 16); }
    char *s = out; while (*s == ' ') s++;
    memmove(out, s, strlen(s) + 1);
    for (size_t n = strlen(out); n && out[n - 1] == ' ';) out[--n] = 0;
}
// "BUILD\tNAME\t0\t0\t0\t0\tFEATURES\n", a row like those of the device lists.
static size_t cpu_row(char *out, size_t cap) {
    char name[49], bits[128]; cpu_brand(name); cpu_names(cpu_read(), bits, sizeof bits);
    int n = snprintf(out, cap, CPU_BUILD "\t%s\t0\t0\t0\t0\t%s\n", name, bits);
    return n < 0 ? 0 : (size_t)n < cap ? (size_t)n : cap - 1;
}
#endif
