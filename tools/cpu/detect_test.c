// What `cpu.h` concludes for processors that nobody here owns. cc -Imedia/native tools/cpu/detect_test.c && ./a.out
#include <assert.h>
#include <stdlib.h>
#include "cpu.h"
enum { AVX1 = 1u << 28, OSX = 1u << 27, SSE42 = 1u << 20, FMA3 = 1u << 12, SSE2D = 1u << 26, B1 = 1u << 3, A2 = 1u << 5, B2 = 1u << 8 };
static void is(const char *who, CpuBits b, const char *want) {
    char got[128]; cpu_names(b, got, sizeof got);
    printf("%-34s %s\n", who, got);
    if (strcmp(got, want)) { fprintf(stderr, "expected: %s\n", want); exit(1); }
}
int main(void) {
    is("x86-64 without AVX", (CpuBits){ 0, SSE2D, 0, 0, 0 }, "SSE2");
    is("Core i5-3330, Ivy Bridge", (CpuBits){ AVX1 | OSX | SSE42, SSE2D, 0, 0, 7 }, "SSE2 SSE4.2 AVX");
    is("AMD FX: FMA and BMI1, no AVX2", (CpuBits){ AVX1 | OSX | SSE42 | FMA3, SSE2D, B1, 1u << 5, 7 }, "SSE2 SSE4.2 AVX FMA BMI1 LZCNT");
    is("Haswell", (CpuBits){ AVX1 | OSX | SSE42 | FMA3, SSE2D, A2 | B1 | B2, 1u << 5, 7 }, "SSE2 SSE4.2 AVX AVX2 FMA BMI1 BMI2 LZCNT");
    is("AVX2 without BMI2", (CpuBits){ AVX1 | OSX | SSE42, SSE2D, A2, 0, 7 }, "SSE2 SSE4.2 AVX AVX2");
    is("Haswell, system without XSAVE", (CpuBits){ AVX1 | SSE42 | FMA3, SSE2D, A2 | B1 | B2, 0, 0 }, "SSE2 SSE4.2 BMI1 BMI2 AVX-turned-off-by-the-system");
    is("Haswell, YMM state not saved", (CpuBits){ AVX1 | OSX | SSE42 | FMA3, SSE2D, A2 | B1 | B2, 0, 3 }, "SSE2 SSE4.2 BMI1 BMI2 AVX-turned-off-by-the-system");
    char row[256]; cpu_row(row, sizeof row); printf("this machine: %s", row);
    char tiny[8]; assert(cpu_row(tiny, sizeof tiny) == 7);
    return 0;
}
