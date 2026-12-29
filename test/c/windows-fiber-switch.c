/* AI-authored Win64 runtime test. From an x64 Visual Studio Developer
 * Command Prompt at the repository root, run build_win then
 * build_win test-context.
 */
#define BENDER_API
#include "bender.h"
#include <xmmintrin.h>

int win64_probe_swap(BenderFiberCtx *from, BenderFiberCtx *to, uint64_t seed);
unsigned short win64_get_x87_control(void);
void win64_set_x87_control(unsigned short control);

static unsigned char fiber_stack[64 * 1024];
static BenderFiberCtx caller_ctx;
static BenderFiberCtx fiber_ctx;
static int progress;

static void check(int ok, const char *message) {
    if (!ok) {
        fprintf(stderr, "Win64 fiber switch: %s\n", message);
        exit(1);
    }
}

static void set_rounding(unsigned mxcsr_mode, unsigned x87_mode) {
    _mm_setcsr((_mm_getcsr() & ~0x6000u) | (mxcsr_mode << 13));
    unsigned control = win64_get_x87_control();
    win64_set_x87_control((unsigned short)((control & ~0x0c00u) | (x87_mode << 10)));
}

static void check_rounding(unsigned mxcsr_mode, unsigned x87_mode) {
    check((_mm_getcsr() & 0x6000u) == (mxcsr_mode << 13), "MXCSR rounding mode");
    check((win64_get_x87_control() & 0x0c00u) == (x87_mode << 10), "x87 rounding mode");
}

static void fiber_entry(void) {
    check_rounding(1, 2);
    set_rounding(3, 1);
    progress = 1;
    check(win64_probe_swap(&fiber_ctx, &caller_ctx, UINT64_C(0xabc012340987def6)),
          "fiber nonvolatile registers");
    check_rounding(3, 1);
    progress = 2;
    bender_fiber_ctx_swap(&fiber_ctx, &caller_ctx);
    check(0, "resumed after completion");
}

int main(void) {
    unsigned mxcsr = _mm_getcsr();
    unsigned short x87 = win64_get_x87_control();
    set_rounding(1, 2);
    bender_fiber_ctx_prime(&fiber_ctx, fiber_stack, sizeof(fiber_stack), fiber_entry);
    set_rounding(2, 3);
    check(win64_probe_swap(&caller_ctx, &fiber_ctx, UINT64_C(0x12958467ab0efdc3)),
          "caller nonvolatile registers on first resume");
    check(progress == 1, "expected first suspension");
    check_rounding(2, 3);
    set_rounding(0, 0);
    check(win64_probe_swap(&caller_ctx, &fiber_ctx, UINT64_C(0xed2651f8023ac974)),
          "caller nonvolatile registers on second resume");
    check(progress == 2, "expected second suspension");
    check_rounding(0, 0);
    _mm_setcsr(mxcsr);
    win64_set_x87_control(x87);
    return 0;
}
