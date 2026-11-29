/* AI-authored f32 formatter round-trip stress test. */
#include "../../build/c/bender.c"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <locale.h>
static int check(Bender x, BenderTVec *v, BenderBuffer *b, uint32_t bits) {
    float f, got; double parsed;
    memcpy(&f, &bits, 4); memcpy(v->data, &bits, 4);
    if (!isfinite(f)) return 0;
    b->count = 0; bender_tvec_element(b, x, 0);
    if (bender_scan_number(b->data, b->count, &parsed)) return 1;
    got = (float) parsed;
    if (f == 0) return got != 0 || b->count != 1 || b->data[0] != '0';
    return memcmp(&f, &got, 4) != 0;
}
int main(void) {
    bender_init();
    BenderTVec *v = tv_new(TV_F32, 1); Bender x = bender_wrap_abstract(v);
    BenderBuffer *b = bender_buffer(128); uint32_t state = 0x1739abcf;
    const uint32_t edges[] = {0,0x80000000,1,0x80000001,0x007fffff,0x00800000,0x7f7fffff,0xff7fffff,0x7f800000,0xff800000,0x7fc00000,0x3f800000,0x3dcccccd};
    for (int locale = 0; locale < 2; ++locale) {
        if (locale && !setlocale(LC_NUMERIC, "de_DE.UTF-8")) { puts("SKIP optional decimal-comma locale"); break; }
        for (unsigned i = 0; i < sizeof(edges)/sizeof(*edges); ++i) if (check(x,v,b,edges[i])) { printf("edge failed %08x\n",edges[i]); return 1; }
        for (unsigned i = 0; i < 1000000; ++i) {
            state ^= state << 13; state ^= state >> 17; state ^= state << 5;
            if (check(x,v,b,state)) { printf("random failed %08x\n", state); return 1; }
        }
        printf("locale %d: 1000000 patterns and edge classes passed\n", locale);
    }
    bender_deinit(); return 0;
}
