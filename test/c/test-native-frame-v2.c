/* AI-authored focused frame identity transaction checks. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include "../../src/core/features.h"
#include "../../src/core/state.h"
#include "../../src/core/fiber.h"
#include "../../src/core/native_activation_v2.h"
extern void bender_native_v2_def_freed(BenderFuncDef *);
static Bender cfun(int32_t argc, Bender *argv) {
    (void)argc; (void)argv; return bender_wrap_nil();
}
static uint32_t execute(BenderNativeInvocationV2 *i, BenderNativeExitV2 *e) {
    (void)i; (void)e; abort();
}
static BenderFunction fn;
static BenderFuncDef def;
static BenderNativeCodeV2 *thread_code;
static void *attach_thread(void *unused) {
    uint64_t id;
    (void)unused;
    assert(!bender_native_register_v2(&fn, thread_code, &id));
    return NULL;
}
static void push(BenderFiber *f, int c) {
    if (c) bender_fiber_cframe(f, cfun);
    else assert(!bender_fiber_funcframe(f, &fn));
}
static void failure(BenderFiber *f, int c, int exhaust) {
    int32_t frame = f->frame, top = f->stacktop, start = f->stackstart;
    int32_t flags = f->flags;
    size_t bytes = (size_t)top * sizeof(Bender);
    Bender *copy = malloc(bytes);
    uint64_t serial = bender_native_frame_v2_lookup(f, frame);
    BenderTryState state;
    memcpy(copy, f->data, bytes);
    if (exhaust) bender_native_activation_v2_test_exhaust(1);
    else bender_native_activation_v2_test_allocation_fail(1);
    if (bender_try(&state) == BENDER_SIGNAL_OK) {
        push(f, c);
        assert(!"resource failure was ignored");
    }
    bender_restore(&state);
    bender_native_activation_v2_test_exhaust(0);
    bender_native_activation_v2_test_allocation_fail(0);
    assert(f->frame == frame && f->stacktop == top && f->stackstart == start);
    assert(f->flags == flags && !memcmp(copy, f->data, bytes));
    assert(bender_native_frame_v2_lookup(f, frame) == serial);
    assert(!bender_native_frame_v2_lookup(f, start));
    free(copy);
}
int main(void) {
    uint32_t word = JOP_RETURN_NIL;
    BenderFiber *f;
    uint64_t previous = 0;
    bender_init();
    def.bytecode = &word; def.bytecode_length = 1; def.slotcount = 4;
    fn.def = &def;
    BenderNativeCodeV2 code = {0};
    uint64_t region = 1, capture = 0, id;
    code.abi = 2; code.size = sizeof(code); code.capabilities = 5;
    code.execute = execute; code.words = &word; code.length = 1;
    code.slotcount = 4; code.region_mask = &region;
    code.known_capture_mask = &capture; code.region_mask_words = 1;
    pthread_t thread;
    f = bender_fiber(&fn, 128, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    assert(!bender_native_frame_v2_lookup(f, f->frame));
    thread_code = &code;
    assert(!pthread_create(&thread, NULL, attach_thread, NULL));
    assert(!pthread_join(thread, NULL));
    /* A zero observation refuses pre-registration frames, never invents IDs. */
    assert(!bender_native_frame_v2_lookup(f, f->frame));
    assert(bender_native_v2_attachment_fast_count() == 1);
    for (int churn = 0; churn < 3; churn++) {
        assert(!bender_native_register_v2(&fn, &code, &id));
        assert(bender_native_v2_attachment_fast_count() == 1);
    }
    for (int c = 0; c < 2; c++) {
        /* Both frame families must reserve before observable mutation. */
        push(f, c);
        failure(f, c, 0);
        failure(f, c, 1);
        push(f, c); /* Recovery after injected exhaustion. */
        uint64_t serial = bender_native_frame_v2_lookup(f, f->frame);
        assert(serial && serial != previous);
        previous = serial;
        int32_t offset = f->frame;
        bender_fiber_popframe(f);
        assert(!bender_native_frame_v2_lookup(f, offset));
        push(f, c);
        serial = bender_native_frame_v2_lookup(f, f->frame);
        assert(serial && serial != previous);
        previous = serial;
        bender_fiber_popframe(f);
        bender_fiber_popframe(f);
        /* Exercise reset/free cleanup independently of frame pop. */
        bender_native_activation_v2_fiber_clear(f);
    }
    push(f, 0);
    assert(bender_native_frame_v2_lookup(f, f->frame));
    int32_t tail_offset = f->frame;
    assert(!bender_fiber_funcframe_tail(f, &fn));
    assert(f->frame == tail_offset);
    assert(!bender_native_frame_v2_lookup(f, tail_offset));
    bender_fiber_popframe(f);
    push(f, 0);
    assert(nv2_count_load(&nv2_frame_total));
    bender_native_v2_def_freed(&def);
    assert(!bender_native_v2_attachment_fast_count());
    bender_fiber_popframe(f);
    assert(!nv2_count_load(&nv2_frame_total));
    push(f, 0);
    assert(!bender_native_frame_v2_lookup(f, f->frame));
    bender_fiber_popframe(f);
    bender_gcunroot(bender_wrap_fiber(f));
    bender_deinit();
    puts("native frame v2 transactions ok");
    return 0;
}
