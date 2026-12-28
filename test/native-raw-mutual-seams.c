/* AI-authored controlled VM frontiers for the emitted mutual executor. */
#include "fiber.h"
#include "state.h"
#include <assert.h>
#include <fenv.h>
#include <stdio.h>
#include "native-mutual-explicit.c"

static BenderFiber *new_fiber(BenderFunction *fn, double n) {
    Bender args[] = {bender_wrap_number(n), bender_wrap_number(1.5)};
    BenderFiber *f = bender_fiber(fn, 8192, 2, args);
    bender_gcroot(bender_wrap_fiber(f));
    bender_collect();
    bender_vm.fiber = f;
    return f;
}

static uint32_t *call_pc(BenderFunction *fn) {
    for (int pc = 0; pc < fn->def->bytecode_length; ++pc)
        if ((fn->def->bytecode[pc] & 255u) == JOP_CALL) return fn->def->bytecode + pc;
    assert(0 && "expected ordinary call");
    return NULL;
}

static void check_call(BenderFiber *f, int32_t frame, BenderFunction *caller, BenderFunction *callee) {
    Bender *s = f->data + frame;
    uint32_t *pc = call_pc(caller);
    assert(NRG_FRAME(s)->func == caller && NRG_FRAME(s)->pc == pc && !NRG_FRAME(s)->env);
    uint32_t callee_slot = *pc >> 16;
    assert(bender_checktype(s[callee_slot], BENDER_FUNCTION) &&
           bender_unwrap_function(s[callee_slot]) == callee);
}

static void check_pending(BenderFiber *f, int count, double n) {
    Bender *args = f->data + f->stackstart;
    assert(f->stacktop == f->stackstart + count);
    assert(bender_unwrap_number(args[0]) == n && bender_unwrap_number(args[1]) == 1.5);
    if (count == 3) assert(bender_unwrap_number(args[2]) == 1.0);
}

static void check_poll(BenderFunction *a, BenderFunction *b, BenderFunction *live_a) {
    BenderFiber *f = new_fiber(a, 5);
    int32_t root = f->frame;
    int32_t child = f->stackstart;
    uint32_t *pc = a->def->bytecode;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = 2;
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_INTERRUPT);
    assert(bender_vm.quantum_remaining == 0);
    assert(f->frame == child && bender_fiber_frame(f)->prevframe == root);
    assert(pc == call_pc(b) && f->stackstart == child + b->def->slotcount + BENDER_FRAME_SIZE);
    check_call(f, child, b, live_a);
    check_call(f, root, a, b);
    check_pending(f, 2, 3.0);
    /* The rebuilt frames and pushed values are already valid GC roots. */
    bender_collect();
    bender_vm.fiber = NULL;
    bender_vm.quantum = 0;
    f->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_unwrap_number(out) == 12.0);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_tail_poll(BenderFunction *a, BenderFunction *b, int budget) {
    BenderFiber *f = new_fiber(a, 406);
    int32_t root = f->frame, child = f->stackstart;
    uint32_t *pc = a->def->bytecode;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = budget;
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_INTERRUPT);
    assert(f->frame == child && bender_fiber_frame(f)->prevframe == root);
    assert(bender_vm.quantum_remaining == 0);
    check_call(f, root, a, b);
    if (budget == 2) {
        assert(bender_fiber_frame(f)->func == b && (*pc & 255u) == JOP_TAILCALL);
        assert(!(bender_fiber_frame(f)->flags & BENDER_STACKFRAME_TAILCALL));
        check_pending(f, 2, 5.0);
    } else {
        check_call(f, child, a, b);
        assert(pc == call_pc(a) && (bender_fiber_frame(f)->flags & BENDER_STACKFRAME_TAILCALL));
        check_pending(f, 3, 4.0);
    }
    bender_collect();
    bender_vm.fiber = NULL;
    bender_vm.quantum = 0;
    f->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    Bender out;
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
    assert(bender_unwrap_number(out) == 24.0);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_bounds(BenderFunction *a, BenderFunction *b) {
    BenderFiber *f = new_fiber(a, 5);
    int32_t root = f->frame;
    uint32_t *pc = a->def->bytecode;
    uint64_t entries = nx_0_entries;
    uint64_t pressure = bender_vm.next_collection;
    bender_vm.next_collection = INT64_MAX;
    assert(bender_native_gc_due());
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_VM && pc == a->def->bytecode);
    bender_vm.next_collection = pressure;
    assert(!fesetround(FE_UPWARD));
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_VM && pc == a->def->bytecode);
    assert(!fesetround(FE_TONEAREST));
    assert(nx_0_entries == entries && f->frame == root && f->stacktop == f->stackstart);
    int32_t capacity = f->capacity;
    f->capacity = f->stackstart + 2;
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_VM && (*pc & 255u) == JOP_PUSH_3);
    assert(f->frame == root && f->stacktop == f->stackstart);
    pc = a->def->bytecode;
    f->capacity = f->stackstart + 3;
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_VM && pc == call_pc(a));
    check_call(f, root, a, b);
    check_pending(f, 3, 4.0);
    pc = a->def->bytecode;
    f->stacktop = f->stackstart;
    f->capacity = capacity;
    bender_vm.quantum = 1;
    bender_vm.quantum_remaining = 3;
    f->maxstack = f->stackstart + 2;
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_VM && pc == call_pc(a));
    assert(f->frame == root && bender_vm.quantum_remaining == 3);
    check_call(f, root, a, b);
    check_pending(f, 3, 4.0);
    bender_vm.quantum = 0;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_depth(BenderFunction *a, BenderFunction *b) {
    BenderFiber *f = new_fiber(a, 300);
    int32_t root = f->frame;
    uint32_t *pc = a->def->bytecode;
    uint64_t edges = nx_0_edges + nx_1_edges;
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_VM);
    assert(pc == call_pc(a));
    check_pending(f, 3, 171.0);
    int32_t frame = f->frame;
    for (int level = 128; level > 0; --level) {
        BenderFunction *caller = level % 2 ? b : a;
        BenderFunction *callee = level % 2 ? a : b;
        check_call(f, frame, caller, callee);
        int32_t prev = NRG_FRAME(f->data + frame)->prevframe;
        assert(frame - prev == callee->def->slotcount + BENDER_FRAME_SIZE);
        frame = prev;
    }
    assert(root == frame && nx_0_edges + nx_1_edges - edges == 128);
    check_call(f, frame, a, b);
    bender_gcunroot(bender_wrap_fiber(f));
}

static void check_fp_commit(BenderFunction *a) {
    BenderFiber *f = new_fiber(a, 1);
    int32_t root = f->frame;
    f->data[root + 1] = bender_wrap_number(1e308);
    uint32_t *pc = a->def->bytecode;
    feclearexcept(FE_ALL_EXCEPT);
    assert(nx_0(f, a->def, &pc) == BENDER_NATIVE_VM);
    assert((fetestexcept(FE_OVERFLOW | FE_INEXACT)) == (FE_OVERFLOW | FE_INEXACT));
    assert(f->frame == root && pc == a->def->bytecode + a->def->bytecode_length - 1);
    assert((*pc & 255u) == JOP_RETURN && bender_unwrap_number(f->data[root + (*pc >> 8)]) == INFINITY);
    feclearexcept(FE_ALL_EXCEPT);
    bender_gcunroot(bender_wrap_fiber(f));
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender pairs;
    assert(!bender_dostring(env, "(def fixture (dofile \"test/native-raw-mutual-factory.ben\"))"
                            "[(get-in fixture ['pair :value]) ((get-in fixture ['make-pair :value]))]",
                            "mutual-seams", &pairs));
    bender_gcroot(pairs);
    assert(bender_checktype(pairs, BENDER_TUPLE));
    const Bender *members = bender_unwrap_tuple(bender_unwrap_tuple(pairs)[0]);
    const Bender *other = bender_unwrap_tuple(bender_unwrap_tuple(pairs)[1]);
    BenderFunction *a = bender_unwrap_function(members[0]);
    BenderFunction *b = bender_unwrap_function(members[1]);
    BenderFunction *a2 = bender_unwrap_function(other[0]);
    BenderFunction *b2 = bender_unwrap_function(other[1]);
    assert(a2 != a && a2->def == a->def && b2 != b && b2->def == b->def);
    assert(bender_native_register(a, &nx_0_code) && bender_native_register(b, &nx_1_code));
    check_poll(a, b, a);
    check_tail_poll(a, b, 2);
    check_tail_poll(a, b, 3);
    check_bounds(a, b);
    check_depth(a, b);
    check_fp_commit(a);
    bender_vm.fiber = NULL;
    Bender unused;
    assert(bender_pcall(bender_unwrap_function(members[2]), 1, other + 1, &unused, NULL) == BENDER_SIGNAL_OK);
    check_poll(a, b2, a2);
    bender_deinit();
    puts("Raw mutual recursion: original PCs, exact pending arguments and frames, GC/FP and depth passed");
    return 0;
}
