/* AI-authored linked ARM64 guard test. The launcher invokes the same counted
 * entry as the VM, so these snapshots can check refusal before VM fallback. */
#include <bender-auto-jit.h>
#include <assert.h>
#include <fenv.h>
#include "../../src/core/tvec.h"

#if !defined(BENDER_AUTO_JIT_MAC) || !defined(BENDER_JIT_LOOP_PROBE) || defined(AJ_USE_C)
#error requires the ARM64 direct counted-loop pilot
#endif

#define WORD(op, a, b, c) ((op) | ((a) << 8) | ((b) << 16) | ((c) << 24))
static const uint32_t words[] = {
    WORD(JOP_LESS_THAN, 3u, 2u, 1u), WORD(JOP_JUMP_IF_NOT, 3u, 6u, 0u),
    WORD(JOP_GET_INDEX, 4u, 0u, 193u), WORD(JOP_ADD_IMMEDIATE, 5u, 4u, 128u),
    WORD(JOP_PUT_INDEX, 0u, 5u, 193u), WORD(JOP_ADD_IMMEDIATE, 2u, 2u, 3u),
    JOP_JUMP | ((0u - 6u) << 8)
};

static uint64_t fpsr(void) {
    uint64_t value;
    __asm__ volatile("mrs %0, fpsr" : "=r"(value));
    return value;
}

static int enter(const uint32_t *body, Bender *frame) {
    return aj_vector_update_loop(body, AJ_VECTOR_UPDATE_DISTANCE, 6, frame);
}

static void refused(const uint32_t *body, Bender *frame, const void *data, size_t bytes) {
    Bender before[6];
    uint64_t cell = 0;
    memcpy(before, frame, sizeof before);
    memcpy(&cell, data, bytes);
    uint64_t status = fpsr();
    assert(!enter(body, frame));
    assert(fpsr() == status);
    assert(!memcmp(frame, before, sizeof before));
    assert(!memcmp(data, &cell, bytes));
}

int main(void) {
    assert(!bender_init());
    aj_vector_update_enabled = 1;
    BenderNativePollView view;
    assert(bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION, sizeof view, &view));
    *view.quantum = 0;
    BenderArray *array = bender_array(194);
    for (unsigned i = 0; i < 194; ++i) bender_array_push(array, bender_wrap_integer(0));
    Bender frame[] = {
        bender_wrap_array(array), bender_wrap_integer(1700), bender_wrap_integer(0),
        bender_wrap_nil(), bender_wrap_nil(), bender_wrap_nil()
    };
    bender_gcroot(frame[0]);
    Bender *cell = array->data + 193;
    *cell = bender_wrap_number(-0.0);
    bender_collect();
    assert(!bender_native_gc_due());
    for (unsigned i = 1; i < AJ_HOT; ++i) refused(words, frame, cell, sizeof *cell);
    assert(enter(words, frame) == AJ_VECTOR_UPDATE_DISTANCE);
    assert(frame[2].number == 384.0 && bender_truthy(frame[3]));
    assert(frame[4].number == -16256.0 && frame[5].number == -16384.0);
    assert(cell->u64 == frame[5].u64 && array->data[192].number == 0.0);

    assert(!feraiseexcept(FE_INEXACT));
    Bender saved_cell = *cell;
    cell->u64 = UINT64_C(0x7ff0000000000001);
    refused(words, frame, cell, sizeof *cell);
    *cell = bender_wrap_nil();
    refused(words, frame, cell, sizeof *cell);
    *cell = saved_cell;
    assert(!fesetround(FE_DOWNWARD));
    refused(words, frame, cell, sizeof *cell);
    assert(fegetround() == FE_DOWNWARD);
    assert(!fesetround(FE_TONEAREST));

    uint32_t changed[sizeof words / sizeof *words];
    memcpy(changed, words, sizeof words);
    changed[3] |= 128u; /* Breakpoint bit in the interior of a hot body. */
    refused(changed, frame, cell, sizeof *cell);
    changed[3] = words[3];
    changed[4] ^= 1u << 24; /* A different store index is not a recurrence. */
    refused(changed, frame, cell, sizeof *cell);
    array->count--;
    refused(words, frame, cell, sizeof *cell);
    array->count++;

    double foreign[194] = {0};
    Bender boxed = frame[0];
    frame[0] = bender_tvec_borrow(foreign, 194, 1, 0);
    refused(words, frame, foreign + 193, sizeof(double));
    frame[0] = boxed;

    bender_gcpressure(UINT64_C(1) << 30);
    assert(bender_native_gc_due());
    refused(words, frame, cell, sizeof *cell);
    bender_collect();
    assert(!bender_native_gc_due());

    __atomic_store_n(view.auto_suspend, 1, __ATOMIC_RELAXED);
    refused(words, frame, cell, sizeof *cell);
    __atomic_store_n(view.auto_suspend, 0, __ATOMIC_RELAXED);
    *view.quantum = 1;
    *view.remaining = 2;
    assert(enter(words, frame) == AJ_VECTOR_UPDATE_DISTANCE);
    assert(*view.remaining == 1); /* only the first of the two latches ran */
    assert(frame[2].number == 390.0 && frame[4].number == -16512.0 &&
           frame[5].number == -16640.0 && cell->u64 == frame[5].u64);
    *view.quantum = 0;

    /* Observe the last writes before the VM's next comparison overwrites
     * the condition slot. It may be recycled for either temporary. */
    for (unsigned cond = 4; cond <= 5; ++cond) {
        memcpy(changed, words, sizeof words);
        changed[0] = WORD(JOP_LESS_THAN, cond, 2u, 1u);
        changed[1] = WORD(JOP_JUMP_IF_NOT, cond, 6u, 0u);
        frame[2] = *cell = bender_wrap_integer(0);
        for (unsigned i = 1; i < AJ_HOT; ++i) refused(changed, frame, cell, sizeof *cell);
        assert(enter(changed, frame) == AJ_VECTOR_UPDATE_DISTANCE);
        assert(frame[4].number == -16256 && frame[5].number == -16384);
        assert(cell->u64 == frame[5].u64);
    }

    bender_gcunroot(boxed);
    bender_deinit();
    puts("vector update guards and poll accounting agree");
    return 0;
}
