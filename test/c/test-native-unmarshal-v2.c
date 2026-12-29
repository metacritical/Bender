/* AI-authored restored-frame refusal policy checks. No executor dispatch. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../src/core/bender-features.h"
#include "../../src/core/state.h"
#include "../../src/core/fiber.h"
#include "../../src/core/native_activation_v2.h"
static uint32_t execute(BenderNativeInvocationV2 *i, BenderNativeExitV2 *e) {
    (void)i; (void)e; abort();
}
int main(void) {
    bender_init();
    BenderFuncDef *d = bender_funcdef_alloc();
    d->slotcount = 4;
    d->max_arity = 0;
    d->bytecode_length = 1;
    d->bytecode = bender_malloc(sizeof(uint32_t));
    d->bytecode[0] = JOP_RETURN_NIL;
    BenderFunction *fn = bender_thunk(d);
    bender_gcroot(bender_wrap_function(fn));
    BenderNativeCodeV2 code = {0};
    uint64_t region = 1, capture = 0, id;
    code.abi = 2; code.size = sizeof(code); code.capabilities = 5;
    code.execute = execute; code.words = d->bytecode; code.length = 1;
    code.slotcount = 4; code.region_mask = &region;
    code.known_capture_mask = &capture; code.region_mask_words = 1;
    assert(!bender_native_register_v2(fn, &code, &id));
    BenderFiber *source = bender_fiber(fn, 128, 0, NULL);
    bender_gcroot(bender_wrap_fiber(source));
    uint64_t original = bender_native_frame_v2_lookup(source, source->frame);
    assert(original);
    BenderBuffer *buf = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(buf));
    bender_marshal(buf, bender_wrap_fiber(source), NULL, 0);
    size_t count = nv2_count_load(&nv2_frame_total);
    for (int round = 0; round < 2; round++) {
        const uint8_t *next = NULL;
        Bender value = bender_unmarshal(buf->data, (size_t)buf->count, 0, NULL, &next);
        assert(bender_checktype(value, BENDER_FIBER));
        BenderFiber *restored = bender_unwrap_fiber(value);
        bender_gcroot(value);
        assert(next == buf->data + buf->count);
#ifdef BENDER_NATIVE_UNMARSHAL_MUTATE_ADMIT
        /* Negative control: simulate an illicit restored-frame census. */
        bender_native_frame_v2_push(restored, restored->frame);
#endif
        assert(restored != source && restored->frame == source->frame);
        assert(restored->stackstart == source->stackstart);
        assert(restored->stacktop == source->stacktop);
        assert(bender_fiber_status(restored) == bender_fiber_status(source));
        for (int32_t off = restored->frame; off; off = bender_stack_frame(restored->data + off)->prevframe) {
            if (bender_native_frame_v2_lookup(restored, off)) {
                fputs("restored frame unexpectedly has native v2 identity\n", stderr);
                return EXIT_FAILURE;
            }
        }
        assert(nv2_count_load(&nv2_frame_total) == count);
        assert(bender_native_frame_v2_lookup(source, source->frame) == original);
        /* A later supported creation gets authority only for its new frame. */
        BenderFunction *loaded = bender_fiber_frame(restored)->func;
        int32_t saved = restored->frame;
        assert(!bender_fiber_funcframe(restored, loaded));
        uint64_t fresh = bender_native_frame_v2_lookup(restored, restored->frame);
        assert(fresh && fresh != original);
        assert(!bender_native_frame_v2_lookup(restored, saved));
        bender_fiber_popframe(restored);
        assert(!bender_native_frame_v2_lookup(restored, saved));
        assert(nv2_count_load(&nv2_frame_total) == count);
        bender_gcunroot(value);
    }
    bender_gcunroot(bender_wrap_buffer(buf));
    bender_gcunroot(bender_wrap_fiber(source));
    bender_gcunroot(bender_wrap_function(fn));
    bender_deinit();
    puts("native unmarshal v2 refusal policy ok");
    return 0;
}
