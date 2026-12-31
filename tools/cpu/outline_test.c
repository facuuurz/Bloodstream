// The border around text. cc -Imedia/native tools/cpu/outline_test.c && ./a.out
#include <stdio.h>
#include "outline.h"
#define CHECK(x) if (!(x)) { fprintf(stderr, "failed: %s\n", #x); return 1; }
int main(void) {
    enum { W = 41, H = 31 }; static uint8_t px[W * H * 4];
    uint8_t *dot = px + (15 * W + 20) * 4; dot[0] = 10; dot[1] = 20; dot[2] = 30; dot[3] = 255; // one opaque pixel in the middle
    text_outline(px, W, H, 5, 0xFF8000FFu);
    int n = 0; for (int i = 0; i < W * H; i++) n += px[i * 4 + 3] > 0;
    CHECK(dot[0] == 10 && dot[2] == 30 && dot[3] == 255);
    uint8_t *side = px + (15 * W + 25) * 4, *out = px + (15 * W + 26) * 4;
    CHECK(side[0] == 0 && side[1] == 0x80 && side[2] == 0xFF && side[3] == 255 && out[3] == 0);
    CHECK(n > 70 && n < 100); // a disc of radius 5 has about 79 pixels
    // Half covered letters let half of the border through; the sum is opaque where the border is.
    memset(px, 0, sizeof px); dot[3] = 128; dot[4 + 3] = 255; text_outline(px, W, H, 2, 0x000000FFu); CHECK(dot[3] == 255);
    memset(px, 0, sizeof px); px[3] = 255; text_outline(px, W, H, 24, 0xFFFFFFFFu); text_outline(px, W, H, 0, 0xFFFFFFFFu); // corners stay inside
    puts("outline ok"); return 0;
}
