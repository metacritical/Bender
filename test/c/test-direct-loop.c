/* AI-authored publication/exit oracle for the opt-in arithmetic backedge.
 * Run in a fresh process: exactly one plan and no prior warmup. */
#define BENDER_JIT_LOOP_PROBE 1
#include <bender-auto-jit.h>
#include <assert.h>
#include <fenv.h>
#include <math.h>

static void refused(const uint32_t *words, unsigned distance, unsigned slots, Bender *frame) {
    Bender before[8];
    memcpy(before, frame, sizeof before);
    feclearexcept(FE_ALL_EXCEPT);
    assert(aj_loop(words, distance, slots, frame) == 0);
    assert(!memcmp(before, frame, sizeof before));
    assert(!fetestexcept(FE_ALL_EXCEPT));
}

int main(void) {
    uint32_t w[AJ_OPS + 1];
    Bender frame[8];
    for (unsigned i = 0; i < 8; ++i) frame[i] = bender_wrap_number(i);
    /* Each instruction aliases RHS and destination, including subtract.
     * A return to the VM is required BEFORE the pending push. */
    for (unsigned i = 0; i < 16; ++i)
        w[i] = JOP_SUBTRACT_NUM | (2u << 8) | (1u << 16) | (2u << 24);
    w[15] = JOP_ADD_IMMEDIATE | (3u << 8) | (2u << 16) | (128u << 24);
    w[16] = JOP_PUSH;
    for (unsigned i = 17; i < AJ_OPS; ++i) w[i] = w[0];
    w[AJ_OPS] = JOP_JUMP;
    for (unsigned i = 1; i < AJ_HOT; ++i) refused(w, AJ_OPS, 8, frame);
    assert(aj_loop(w, AJ_OPS, 8, frame) == 16);
    assert(bender_unwrap_number(frame[2]) == -1 && bender_unwrap_number(frame[3]) == -129);
    assert(AJ_READ(aj_published) == 1);
    /* The cache cannot authorize a shorter frame or a changed interior,
     * redefined exit, breakpoint, invalid live-in, or non-default FP mode. */
    refused(w, 15, 8, frame);
    refused(w, AJ_OPS, 7, frame);
    for (unsigned i = 0; i <= 16; ++i) {
        w[i] ^= 0x80u;
        refused(w, AJ_OPS, 8, frame);
        w[i] ^= 0x80u;
    }
    w[12] ^= 1u << 24;
    refused(w, AJ_OPS, 8, frame);
    w[12] ^= 1u << 24;
    Bender saved = frame[1];
    frame[1] = bender_wrap_nil();
    refused(w, AJ_OPS, 8, frame);
    frame[1] = bender_wrap_number(INFINITY);
    refused(w, AJ_OPS, 8, frame);
    frame[1] = bender_wrap_number(-0x1.0000000000001p32);
    refused(w, AJ_OPS, 8, frame);
    frame[1] = saved;
    assert(!fesetround(FE_DOWNWARD));
    refused(w, AJ_OPS, 8, frame);
    assert(!fesetround(FE_TONEAREST));
#ifdef BENDER_DIRECT_X86
    /* A subnormal live-in is refused even with all traps masked. */
    frame[1] = bender_wrap_number(0x1p-1074);
    refused(w, AJ_OPS, 8, frame);
    frame[1] = saved;
    /* Normal live-ins still refuse when only the x87 denormal trap is
     * unmasked. Leave MXCSR alone. */
    unsigned short control;
    __asm__ volatile("fnstcw %0" : "=m"(control));
    unsigned short trap = control & ~2u;
    __asm__ volatile("fnclex; fldcw %0" : : "m"(trap) : "memory");
    refused(w, AJ_OPS, 8, frame);
    __asm__ volatile("fldcw %0" : : "m"(control) : "memory");
#endif
    assert(aj_loop(w, AJ_OPS, 8, frame) == 16);
    assert(bender_unwrap_number(frame[2]) == 2 && bender_unwrap_number(frame[3]) == -126);
    for (unsigned i = 0; i < 8; ++i)
        if (i != 3) assert(bender_unwrap_number(frame[i]) == i);
    puts("loop: original PC 16, exact frame, cold and stale plan refusals passed");
    return 0;
}
