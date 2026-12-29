/* AI-authored linked forwarding ABI, child precedence and V2 guard regression. */
#include "bender-features.h"
#include <assert.h>
#include <bender.h>
#include <bender-native-v2.h>
#include <string.h>
#if defined(__APPLE__) || defined(__linux__)
#include <pthread.h>
#endif
#include "state.h"
#include "fiber.h"
#include "native_registry_v2.h"
#include "native_activation_v2.h"

static BenderNativeStep execute(BenderFiber *f, BenderFuncDef *def, uint32_t **pc) {
    (void)f; (void)def; (void)pc;
    return BENDER_NATIVE_VM;
}

static uint32_t execute_v2(BenderNativeInvocationV2 *inv, BenderNativeExitV2 *exit) {
    (void)inv; (void)exit;
    return BENDER_NATIVE_V2_UNAVAILABLE;
}

static const uint32_t parent_words[] = {JOP_CLOSURE | (1u << 8), JOP_PUSH, JOP_TAILCALL | (1u << 8)};
static const uint32_t child_words[] = {JOP_RETURN};
static const uint32_t unrelated_words[] = {JOP_RETURN_NIL};
static const uint64_t parent_mask = 4, child_mask = 1;
/* Complete legacy positional initializer: must compile with
 * -Werror=missing-field-initializers on the unchanged descriptor layout. */
static const BenderNativeCode child_code = {
    execute, child_words, NULL, &child_mask, 1, 1, 1, 1, 1, 0, 0, 1, 0, NULL, 0
};
#if defined(__APPLE__) || defined(__linux__)
static void *publish_child(void *unused) {
    (void)unused;
    bender_native_registry_add(&child_code);
    return NULL;
}
#endif
static const BenderNativeCode unrelated_code = {
    execute, unrelated_words, NULL, &child_mask, 1, 1, 1, 1, 1, 0, 0, 1, 0, NULL, 0
};
static const BenderNativeForwardCode forward = {
    {execute, parent_words, NULL, &parent_mask, 3, 2, 1, 1, 1, BENDER_FUNCDEF_FLAG_HASDEFS,
     0, 1, 0, NULL, BENDER_NATIVE_FORWARD | BENDER_NATIVE_DEFER_PC},
    {child_words, 1, 1, 1, 0}
};
typedef char legacy_descriptor_size[sizeof(BenderNativeCode) == 88 ? 1 : -1];
static BenderFunction child_fn, parent_fn, previous_fn;

typedef struct {
    BenderFuncDef child, parent, previous;
    BenderFuncDef *children[1];
    BenderFiber fiber;
    Bender data[64];
    uint32_t parent_pc[3], child_pc[1], previous_pc[2];
} ForwardFrame;

static void init_frame(ForwardFrame *frame) {
    memcpy(frame->parent_pc, parent_words, sizeof(parent_words));
    memcpy(frame->child_pc, child_words, sizeof(child_words));
    frame->previous_pc[0] = JOP_CALL;
    frame->previous_pc[1] = JOP_RETURN_NIL;
    frame->child.bytecode = frame->child_pc;
    frame->child.bytecode_length = 1;
    frame->child.arity = frame->child.min_arity = frame->child.max_arity = frame->child.slotcount = 1;
    frame->parent.bytecode = frame->parent_pc;
    frame->parent.bytecode_length = 3;
    frame->parent.arity = frame->parent.min_arity = frame->parent.max_arity = 1;
    frame->parent.slotcount = 2;
    frame->parent.flags = BENDER_FUNCDEF_FLAG_HASDEFS;
    frame->children[0] = &frame->child;
    frame->parent.defs = frame->children;
    frame->parent.defs_length = 1;
    frame->previous.bytecode = frame->previous_pc;
    frame->previous.bytecode_length = 2;
    frame->previous.slotcount = 1;

    child_fn.def = &frame->child;
    parent_fn.def = &frame->parent;
    previous_fn.def = &frame->previous;
    BenderFiber *fiber = &frame->fiber;
    fiber->data = frame->data;
    fiber->frame = 2 * BENDER_FRAME_SIZE + 1;
    fiber->stackstart = fiber->frame + frame->parent.slotcount + BENDER_FRAME_SIZE;
    fiber->stacktop = fiber->stackstart + 1;
    fiber->capacity = fiber->maxstack = 64;
    BenderStackFrame *previous = bender_stack_frame(frame->data + BENDER_FRAME_SIZE);
    previous->func = &previous_fn;
    previous->pc = frame->previous_pc;
    BenderStackFrame *parent = bender_fiber_frame(fiber);
    parent->func = &parent_fn;
    parent->pc = frame->parent_pc + 2;
    parent->prevframe = BENDER_FRAME_SIZE;
    frame->data[fiber->frame] = bender_wrap_integer(3);
    frame->data[fiber->frame + 1] = bender_wrap_function(&child_fn);
    frame->data[fiber->stackstart] = frame->data[fiber->frame];
}

static BenderFunction *probe(ForwardFrame *frame, uint32_t *generation) {
    return bender_native_forward_enter(&frame->fiber, &frame->parent, &forward.code,
                                       frame->parent_pc + 2, generation);
}

static void check_v2(ForwardFrame *frame) {
    uint32_t word = JOP_RETURN_NIL;
    uint64_t capture = 0, id = 0;
    BenderFuncDef other = {0};
    other.bytecode = &word;
    other.bytecode_length = 1;
    other.slotcount = 1;
    BenderFunction fn = {0};
    fn.def = &other;
    BenderNativeCodeV2 code = {
        .abi = BENDER_NATIVE_V2_ABI, .size = sizeof(code),
        .capabilities = BENDER_NATIVE_V2_BOUND_POLL | BENDER_NATIVE_V2_CALLBACK,
        .execute = execute_v2, .words = &word, .region_mask = &child_mask,
        .known_capture_mask = &capture, .length = 1, .slotcount = 1, .region_mask_words = 1
    };
    uint32_t generation;
    assert(probe(frame, &generation) == &child_fn);
    assert(bender_native_register_v2(&fn, &code, &id) == BENDER_NATIVE_V2_OK && id);
    assert(NV2_FRAME_ENABLED() && !bender_native_forward_commit_ok(generation));
    assert(probe(frame, &generation) == NULL);
    bender_native_v2_def_freed(&other);
    assert(!NV2_FRAME_ENABLED() && probe(frame, &generation) == &child_fn);
    assert(bender_native_forward_commit_ok(generation));
}

int main(void) {
    bender_init();
    ForwardFrame frame = {0};
    init_frame(&frame);
    BenderNativeCode plain = forward.code;
    int count = bender_native_registry_count();
    bender_native_registry_add(&plain);
    assert(bender_native_registry_count() == count);
    assert(!bender_native_matches(&frame.parent, &plain));
    assert(!bender_native_matches(&frame.parent, &forward.code));

    bender_native_forward_registry_add(&forward);
    assert(bender_native_registry_count() == count + 1);
    assert(!bender_native_matches(&frame.parent, &plain));
    assert(bender_native_unique_lookup(&frame.parent) == &forward.code);
    assert(bender_native_register(&parent_fn, &forward.code));
    bender_vm.next_collection = 0;
    bender_vm.gc_interval = SIZE_MAX / 2;
    bender_vm.gc_minor_threshold = SIZE_MAX / 2;
    bender_vm.fiber = &frame.fiber;
    uint32_t generation;
    assert(probe(&frame, &generation) == &child_fn);
    assert(bender_native_forward_commit_ok(generation));

    /* A warm proof must continue to check all live inputs. In particular,
     * another definition using this descriptor can have different debug
     * metadata, and a suspended frame can have edited argument slots. */
    assert(probe(&frame, &generation) == &child_fn);
    frame.child.symbolmap_length = 1;
    assert(probe(&frame, &generation) == NULL);
    BenderSymbolMap invalid = {0};
    frame.child.symbolmap = &invalid;
    assert(probe(&frame, &generation) == NULL);
    frame.child.symbolmap = NULL;
    frame.child.symbolmap_length = -1;
    assert(probe(&frame, &generation) == NULL);
    frame.child.symbolmap_length = 0;
    frame.child.slotcount++;
    assert(probe(&frame, &generation) == NULL);
    frame.child.slotcount--;
    frame.parent_pc[1] |= 1u << 8;
    assert(probe(&frame, &generation) == NULL);
    frame.parent_pc[1] = JOP_PUSH;
    frame.data[frame.fiber.stackstart] = bender_wrap_number(-0.0);
    frame.data[frame.fiber.frame] = bender_wrap_number(0.0);
    assert(probe(&frame, &generation) == NULL);
    frame.data[frame.fiber.stackstart] = frame.data[frame.fiber.frame];
    assert(probe(&frame, &generation) == &child_fn);

    frame.child_pc[0] = JOP_RETURN_NIL;
    assert(!bender_native_matches(&frame.parent, &forward.code));
    assert(probe(&frame, &generation) == NULL);
    frame.child_pc[0] = JOP_RETURN;
    check_v2(&frame);

    /* Fresh definitions can share a descriptor's absence proof. Keep
     * checking definition-specific metadata and attachments on this path. */
    ForwardFrame fresh = {0};
    init_frame(&fresh);
    bender_vm.fiber = &fresh.fiber;
    assert(bender_native_register(&parent_fn, &forward.code));
    assert(probe(&fresh, &generation) == &child_fn);
    fresh.child.symbolmap_length = 1;
    fresh.child.symbolmap = &invalid;
    assert(probe(&fresh, &generation) == NULL);
    fresh.child.symbolmap_length = 0;
    fresh.child.symbolmap = NULL;
    assert(probe(&fresh, &generation) == &child_fn);
    /* Explicit attachment has precedence without a registry publication. */
    assert(bender_native_register(&child_fn, &child_code));
    assert(bender_native_forward_commit_ok(generation));
    assert(probe(&fresh, &generation) == NULL);

    init_frame(&frame);
    bender_vm.fiber = &frame.fiber;
    assert(probe(&frame, &generation) == &child_fn);
    uint32_t before_publication = generation;
    bender_native_registry_add(&unrelated_code);
    assert(!bender_native_forward_commit_ok(before_publication));
    assert(probe(&frame, &generation) == &child_fn);
    assert(generation != before_publication && bender_native_forward_commit_ok(generation));
    uint32_t attach_generation = frame.child.native_attach_gen;
#if defined(__APPLE__) || defined(__linux__)
    pthread_t publisher;
    assert(!pthread_create(&publisher, NULL, publish_child, NULL));
    assert(!pthread_join(publisher, NULL));
#else
    bender_native_registry_add(&child_code);
#endif
    assert(bender_native_unique_lookup(&frame.child) == &child_code);
    assert(!bender_native_forward_commit_ok(generation));
    assert(probe(&frame, &generation) == NULL);
    assert(!frame.child.native_code && frame.child.native_attach_gen == attach_generation);
    assert(bender_native_try_attach(&frame.child));
    assert(frame.child.native_code == &child_code && probe(&frame, &generation) == NULL);

    /* A second publication makes the match ambiguous. A fresh child with
     * no attachment must still defer, even after a failed VM lookup. */
    ForwardFrame other = {0};
    init_frame(&other);
    bender_vm.fiber = &other.fiber;
    assert(bender_native_register(&parent_fn, &forward.code));
    bender_native_registry_add(&child_code);
    assert(!bender_native_try_attach(&other.child));
    assert(!other.child.native_code && probe(&other, &generation) == NULL);

    bender_vm.fiber = NULL;
    bender_deinit();
    return 0;
}
