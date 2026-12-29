/* AI-authored focused frame identity transaction checks. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <pthread.h>
#include "../../src/core/bender-features.h"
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
static int hash_mode, hash_calls, hash_collect, tail_callbacks;
static BenderFiber *nested_fiber, *reset_fiber;
static uint64_t callback_serial;
static int32_t callback_offset;
static int32_t reset_hash(void *p, size_t len) {
    (void)p; (void)len;
    hash_calls++;
    if (hash_collect) bender_collect();
    if (hash_mode == 1) bender_panic("reset hash panic");
    if (hash_mode == 2 || hash_mode == 3) {
        int panic_nested = hash_mode == 3;
        hash_mode = panic_nested ? 1 : 0;
        Bender args[2] = {bender_wrap_abstract(p), bender_wrap_nil()};
        assert(bender_fiber_reset(nested_fiber, &fn,
                                  panic_nested ? 2 : 0, args));
    }
    if (hash_mode == 4 || hash_mode == 5) {
        int push_frame = hash_mode == 5;
        hash_mode = 0;
        if (push_frame && tail_callbacks) assert(!bender_fiber_funcframe_tail(reset_fiber, &fn));
        else if (push_frame) assert(!bender_fiber_funcframe(reset_fiber, &fn));
        else assert(bender_fiber_reset(reset_fiber, &fn, 0, NULL));
        callback_offset = reset_fiber->frame;
        callback_serial = bender_native_frame_v2_lookup(reset_fiber, callback_offset);
    }
    return 7;
}
static const BenderAbstractType reset_key_type = {
    .name = "reset-key", .hash = reset_hash
};
static void callback_resets(BenderFiber *f) {
    Bender key = bender_wrap_abstract(bender_abstract(&reset_key_type, 0));
    Bender args[2] = {key, bender_wrap_nil()};
    BenderTryState state;
    bender_gcroot(key);
    nested_fiber = bender_fiber(&fn, 128, 0, NULL);
    bender_gcroot(bender_wrap_fiber(nested_fiber));
    size_t attachments = bender_native_v2_attachment_fast_count();
    /* Collection from tuple hashing has a possible pre-existing HEAD lifetime
     * issue in arena 1, tracked separately. RESET_HEAD_CALLBACK runs this exact
     * fixture without v2 authority for observable-outcome comparison. The
     * longjmp ownership checks do not collect and run under ASan in both arenas. */
    hash_collect = getenv("RESET_HEAD_CALLBACK") != NULL || getenv("RESET_V2_CALLBACK") != NULL;
    for (int st = 0; st < 2; st++) {
        def.flags = BENDER_FUNCDEF_FLAG_VARARG | (st ? BENDER_FUNCDEF_FLAG_STRUCTARG : 0);
        def.max_arity = INT32_MAX;
        for (int mode = 0; mode < (hash_collect ? 4 : 6); mode++) {
            reset_fiber = f;
            callback_serial = 0;
            hash_mode = mode; hash_calls = 0;
            if (bender_try(&state) == BENDER_SIGNAL_OK) {
                if (tail_callbacks) {
                    bender_fiber_push(f, args[0]);
                    bender_fiber_push(f, args[1]);
                    assert(!bender_fiber_funcframe_tail(f, &fn));
                } else assert(bender_fiber_reset(f, &fn, 2, args));
                assert(mode != 1 && mode != 3);
            } else assert(mode == 1 || mode == 3);
            bender_restore(&state);
            assert(hash_calls);
            if (mode >= 4) {
                uint64_t committed = bender_native_frame_v2_lookup(f, f->frame);
                assert(callback_serial && committed && committed != callback_serial);
                if (callback_offset != f->frame)
                    assert(!bender_native_frame_v2_lookup(f, callback_offset));
                assert(nv2_count_load(&nv2_frame_total) == 1);
            }
            bender_native_activation_v2_fiber_clear(f);
            bender_native_activation_v2_fiber_clear(nested_fiber);
            assert(!nv2_count_load(&nv2_frame_total));
            assert(bender_native_v2_attachment_fast_count() == attachments);
            printf("reset callback struct=%d mode=%d calls=%d\n", st, mode, hash_calls);
        }
    }
    def.flags = 0; def.max_arity = 0;
    bender_gcunroot(key);
    bender_gcunroot(bender_wrap_fiber(nested_fiber));
}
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
    if (getenv("RESET_HEAD_CALLBACK")) {
        tail_callbacks = getenv("TAIL_CALLBACK") != NULL;
        callback_resets(f);
        bender_deinit();
        return 0;
    }
    thread_code = &code;
    assert(!pthread_create(&thread, NULL, attach_thread, NULL));
    assert(!pthread_join(thread, NULL));
    /* A zero observation refuses pre-registration frames, never invents IDs. */
    assert(!bender_native_frame_v2_lookup(f, f->frame));
    assert(bender_native_v2_attachment_fast_count() == 1);
    if (getenv("TAIL_CALLBACK")) {
        tail_callbacks = 1;
        callback_resets(f);
        bender_native_v2_def_freed(&def);
        bender_deinit();
        return 0;
    }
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
    /* AI-authored reset reservation: failures preserve all observable state. */
    push(f, 0);
    {
        int32_t frame = f->frame, top = f->stacktop, start = f->stackstart;
        uint64_t serial = bender_native_frame_v2_lookup(f, frame);
        int32_t flags = f->flags;
        size_t bytes = (size_t)top * sizeof(Bender);
        Bender *copy = malloc(bytes);
        memcpy(copy, f->data, bytes);
        BenderTryState state;
        bender_native_activation_v2_test_allocation_fail(1);
        if (bender_try(&state) == BENDER_SIGNAL_OK) {
            bender_fiber_reset(f, &fn, 0, NULL);
            assert(!"reset reservation failure ignored");
        }
        bender_restore(&state);
        bender_native_activation_v2_test_allocation_fail(0);
        assert(frame == f->frame && top == f->stacktop && start == f->stackstart);
        assert(serial == bender_native_frame_v2_lookup(f, frame));
        assert(flags == f->flags && !memcmp(copy, f->data, bytes));
        free(copy);
        assert(bender_fiber_reset(f, &fn, 0, NULL) == f);
        assert(bender_native_frame_v2_lookup(f, f->frame));
        assert(serial != bender_native_frame_v2_lookup(f, f->frame));
    }
    int32_t tail_offset = f->frame;
    uint64_t tail_serial = bender_native_frame_v2_lookup(f, tail_offset);
    size_t tail_count = nv2_count_load(&nv2_frame_total);
    for (int fail = 0; fail < 2; fail++) {
        BenderTryState state;
        int32_t top = f->stacktop, start = f->stackstart;
        size_t bytes = (size_t)top * sizeof(Bender);
        Bender *copy = malloc(bytes);
        memcpy(copy, f->data, bytes);
        if (fail) bender_native_activation_v2_test_exhaust(1);
        else bender_native_activation_v2_test_allocation_fail(1);
        if (bender_try(&state) == BENDER_SIGNAL_OK) {
            bender_fiber_funcframe_tail(f, &fn);
            assert(!"tail reservation failure ignored");
        }
        bender_restore(&state);
        bender_native_activation_v2_test_exhaust(0);
        bender_native_activation_v2_test_allocation_fail(0);
        assert(top == f->stacktop && start == f->stackstart);
        assert(f->frame == tail_offset && !memcmp(copy, f->data, bytes));
        assert(tail_serial == bender_native_frame_v2_lookup(f, tail_offset));
        assert(tail_count == nv2_count_load(&nv2_frame_total));
        free(copy);
    }
    for (int i = 0; i < 3; i++) {
        assert(!bender_fiber_funcframe_tail(f, &fn));
        uint64_t fresh = bender_native_frame_v2_lookup(f, tail_offset);
        assert(f->frame == tail_offset && fresh && fresh != tail_serial);
        assert(tail_count == nv2_count_load(&nv2_frame_total));
        tail_serial = fresh;
    }
    bender_fiber_popframe(f);
    bender_native_activation_v2_fiber_clear(f);
    callback_resets(f);
    tail_callbacks = 1;
    assert(bender_fiber_reset(f, &fn, 0, NULL));
    callback_resets(f);
    tail_callbacks = 0;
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
