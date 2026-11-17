/* AI-authored standalone differential for the nine-PC weighted reduction.
 * Include two independently emitted descriptors; never publish both identical
 * shapes to the lazy registry. Runtime ABI and release telemetry are unchanged. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int region_allowed = 1, first_entry_only, gate_attempts;
static uint64_t region_entries, retired[9];
static int retirement_trace[128], retirement_count, trace_enabled;
#define NX_NUMERIC_LOOP_ENTER() (region_allowed && (!first_entry_only || gate_attempts++ == 0))
#define BENDER_NATIVE_NUMERIC_LOOP_HOOK(pc) do { assert((pc) == 2); region_entries++; } while (0)
#define BENDER_NATIVE_NUMERIC_LOOP_RETIRE_HOOK(pc) do { \
    assert((pc) >= 2 && (pc) <= 7); retired[pc]++; \
    if (trace_enabled) { assert(retirement_count < 128); retirement_trace[retirement_count++] = (pc); } \
} while (0)
#include NATIVE_WEIGHTED_RESIDENT_C
#include NATIVE_WEIGHTED_GENERIC_C

static const BenderNativeCode *codes[] = {NULL, &nx_201_code, &nx_200_code};
static BenderFunction *functions[3];
static int overloads;

/* Numeric payload bytes, deliberately not bender_equals: +0 and -0 differ. */
static void same_value(Bender a, Bender b) {
    assert(bender_type(a) == bender_type(b));
    if (bender_checktype(a, BENDER_NUMBER)) {
        double x = bender_unwrap_number(a), y = bender_unwrap_number(b);
        assert(!memcmp(&x, &y, sizeof x));
    } else assert(bender_equals(a, b));
}
static Bender *slots(BenderFiber *f) { return f->data + f->frame; }
static int pc_of(BenderFiber *f) {
    BenderStackFrame *fr = bender_fiber_frame(f);
    return (int)(fr->pc - fr->func->def->bytecode);
}
static void same_slots(BenderFiber *a, BenderFiber *b) {
    for (int i = 0; i < 6; i++) same_value(slots(a)[i], slots(b)[i]);
}
static void same_parked(BenderFiber *a, BenderFiber *b) {
    assert(pc_of(a) == pc_of(b));
    assert(a->flags == b->flags);
    same_slots(a, b);
}
static BenderFunction *assembled(const BenderNativeCode *c) {
    BenderFuncDef *d = bender_funcdef_alloc();
    d->flags = c->flags; d->slotcount = c->slotcount; d->arity = c->arity;
    d->min_arity = c->min_arity; d->max_arity = c->max_arity;
    d->bytecode_length = c->length;
    d->bytecode = bender_malloc((size_t)c->length * sizeof(uint32_t));
    memcpy(d->bytecode, c->words, (size_t)c->length * sizeof(uint32_t));
    assert(c->constants_length == 0);
    BenderFunction *f = bender_thunk(d);
    bender_gcroot(bender_wrap_function(f));
    return f;
}
static void attach(int mode) {
    if (mode) assert(bender_native_register(functions[mode], codes[mode]));
    else functions[mode]->def->native_code = NULL;
}
static BenderFiber *spawn(int mode, int pc, const Bender seed[6]) {
    BenderFiber *f = bender_fiber(functions[mode], 64, 2, seed);
    assert(f); bender_gcroot(bender_wrap_fiber(f));
    memcpy(slots(f), seed, 6 * sizeof(Bender));
    bender_fiber_frame(f)->pc = functions[mode]->def->bytecode + pc;
    return f;
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static void seed_values(Bender s[6], double n, double scale) {
    s[0] = bender_wrap_number(n); s[1] = bender_wrap_number(scale);
    s[2] = bender_wrap_number(-0.0); s[3] = bender_wrap_number(0.0);
    s[4] = bender_wrap_nil(); s[5] = bender_wrap_nil();
}
static BenderNativeStep execute(int mode, BenderFiber *f, int budget) {
    BenderFuncDef *d = functions[mode]->def;
    uint32_t *pc = bender_fiber_frame(f)->pc;
    bender_vm.quantum = budget != 0;
    bender_vm.quantum_remaining = budget;
    BenderNativeStep step = codes[mode]->execute(f, d, &pc);
    bender_fiber_frame(f)->pc = pc;
    bender_vm.quantum = 0;
    return step;
}
static void direct_pair(int pc, Bender seed[6], int budget, int expect_raw) {
    BenderFiber *g = spawn(1, pc, seed), *r = spawn(2, pc, seed);
    uint64_t before = region_entries;
    gate_attempts = 0;
    BenderNativeStep a = execute(1, g, budget), b = execute(2, r, budget);
    assert(a == b && pc_of(g) == pc_of(r));
    same_slots(g, r);
    if (expect_raw >= 0) assert((region_entries > before) == expect_raw);
    release(g); release(r);
}
static void direct_tests(void) {
    Bender s[6];
    /* Arbitrary legal bytecode entry, including non-head generic dispatch. */
    for (int pc = 0; pc < 9; pc++) {
        seed_values(s, 4, 0.25); s[3] = bender_wrap_number(1);
        s[4] = bender_wrap_true(); s[5] = bender_wrap_number(-0.5);
        direct_pair(pc, s, 0, pc == 8 ? 0 : -1);
    }
    /* A heap sentinel in initially untouched temp5 must survive a zero-trip
     * exit and GC while the direct descriptor has stopped at original ret8. */
    seed_values(s, -0.0, -0.0); s[3] = bender_wrap_number(-0.0);
    s[5] = bender_wrap_table(bender_table(1));
    BenderFiber *g = spawn(1, 2, s), *r = spawn(2, 2, s);
    assert(execute(1, g, 0) == BENDER_NATIVE_VM);
    assert(execute(2, r, 0) == BENDER_NATIVE_VM);
    assert(pc_of(r) == 8); same_slots(g, r);
    same_value(slots(r)[2], s[2]); same_value(slots(r)[3], s[3]);
    same_value(slots(r)[5], s[5]); bender_collect();
    assert(bender_checktype(slots(r)[5], BENDER_TABLE)); same_slots(g, r);
    release(g); release(r);

    /* Safe-domain/type rejection must run the existing generic path within
     * the SAME call; its effect frontier, PC and all slots are the oracle. */
    const struct { int slot; double value; } rejected[] = {
        {0, -1}, {0, 0.5}, {0, NAN}, {0, -INFINITY},
        {1, NAN}, {1, INFINITY}, {1, -INFINITY}, {1, 1e101},
        {2, NAN}, {2, INFINITY}, {2, -INFINITY}, {2, -1e101},
        {3, -1}, {3, 0.5}, {3, INFINITY}, {3, NAN}
    };
    first_entry_only = 1; /* A rejected counter can become valid next trip. */
    for (size_t i = 0; i < sizeof rejected / sizeof *rejected; i++) {
        seed_values(s, 2, 0.25);
        s[rejected[i].slot] = bender_wrap_number(rejected[i].value);
        direct_pair(2, s, 0, 0);
    }
    seed_values(s, 1000001, 0.25); s[3] = s[0]; direct_pair(2, s, 0, 0);
    seed_values(s, INFINITY, 0.25); s[3] = s[0]; direct_pair(2, s, 0, 0);
    seed_values(s, 2, 0.25); s[3] = bender_wrap_number(3); direct_pair(2, s, 0, 0);
    for (int slot = 0; slot < 4; slot++) {
        seed_values(s, 2, 0.25); s[slot] = bender_cstringv("bad operand");
        direct_pair(2, s, 0, 0);
    }
    first_entry_only = 0;
    region_allowed = 0;
    seed_values(s, 3, 0.25); direct_pair(2, s, 0, 0);
    region_allowed = 1;

    /* Exact raw retirement order and an independent arithmetic/slot oracle. */
    seed_values(s, 2, 0.25); s[2] = bender_wrap_number(0.0);
    r = spawn(2, 2, s); trace_enabled = 1; retirement_count = 0;
    assert(execute(2, r, 0) == BENDER_NATIVE_VM); trace_enabled = 0;
    const int expected[] = {2,3,4,5,6,7,2,3,4,5,6,7,2,3};
    assert(retirement_count == (int)(sizeof expected / sizeof *expected));
    assert(!memcmp(expected, retirement_trace, sizeof expected));
    assert(pc_of(r) == 8);
    same_value(slots(r)[2], bender_wrap_number(0.25));
    same_value(slots(r)[3], bender_wrap_number(2));
    same_value(slots(r)[4], bender_wrap_false());
    same_value(slots(r)[5], bender_wrap_number(0.25)); release(r);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    for (int budget = 1; budget <= 2; budget++) {
        seed_values(s, 8, -0.25); s[2] = bender_wrap_number(0.0);
        direct_pair(2, s, budget, 1);
        r = spawn(2, 2, s);
        assert(execute(2, r, budget) == BENDER_NATIVE_INTERRUPT);
        assert(pc_of(r) == 7);
        same_value(slots(r)[3], bender_wrap_number(budget));
        same_value(slots(r)[2], bender_wrap_number(budget == 1 ? 0.0 : -0.25));
        same_value(slots(r)[4], bender_wrap_true());
        same_value(slots(r)[5], bender_wrap_number(budget == 1 ? -0.0 : -0.25));
        bender_collect(); release(r);
    }
#endif
    /* One-past-end is rejected without effects, not dispatched as a label. */
    seed_values(s, 2, 1); direct_pair(9, s, 0, 0);
    puts("weighted direct: all entries, guard frontiers, poll7/exit8, exact slots and numeric bits passed");
}

/* Three synchronized fibers keep parked heap values rooted while collections
 * happen between every resume. Error strings are semantic values; numbers are
 * always compared as payload bits, including signed zero and NaN. */
static void vm_case(int entry, Bender seed[6], int budget, int autosuspend,
                    int expected_error_pc, int expected_overloads) {
    BenderFiber *f[3]; Bender out[3]; BenderSignal signals[3];
    for (int m = 0; m < 3; m++) { attach(m); f[m] = spawn(m, entry, seed); }
    int interrupts = 0, done = 0;
    for (int resume = 0; resume < 128; resume++) {
        if (autosuspend && resume == 0) bender_interpreter_interrupt(NULL);
        for (int m = 0; m < 3; m++) {
            overloads = 0;
            bender_vm.quantum = budget && (budget != 1 || resume < 3);
            bender_vm.quantum_inherit = bender_vm.quantum ? budget : 0;
            signals[m] = bender_continue(f[m], bender_wrap_nil(), out + m);
            assert(overloads == (signals[m] == BENDER_SIGNAL_INTERRUPT ? 0 : expected_overloads));
            /* Allocations and GC cannot invalidate the other parked frames. */
            if (signals[m] == BENDER_SIGNAL_INTERRUPT) bender_collect();
        }
        if (autosuspend && resume == 0) bender_interpreter_interrupt_handled(NULL);
        assert(signals[0] == signals[1] && signals[1] == signals[2]);
        same_value(out[0], out[1]); same_value(out[0], out[2]);
        if (signals[0] != BENDER_SIGNAL_INTERRUPT) {
            assert(signals[0] == (expected_error_pc >= 0 ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
            if (expected_error_pc >= 0) {
                assert(pc_of(f[0]) == expected_error_pc);
                same_parked(f[0], f[1]); same_parked(f[0], f[2]);
            }
            done = 1; break;
        }
        assert(pc_of(f[0]) == 7);
        same_parked(f[0], f[1]); same_parked(f[0], f[2]);
        if (autosuspend && resume == 0) assert(bender_vm.quantum_remaining == budget);
        interrupts++;
    }
    assert(done);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    if ((budget || autosuspend) && expected_error_pc < 0) assert(interrupts > 0);
#else
    assert(interrupts == 0);
#endif
    bender_vm.quantum = 0; bender_vm.quantum_inherit = 0;
    for (int m = 0; m < 3; m++) release(f[m]);
}
static Bender add_once(int32_t argc, Bender *argv) {
    assert(argc == 2); overloads++;
    double rhs = bender_getnumber(argv, 1);
    bender_collect(); /* Exercises the generic VM's post-call slot reload. */
    return bender_wrap_number(100.0 + rhs);
}
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
static void parked_mutation(int bad) {
    Bender s[6], out[3]; BenderFiber *f[3];
    BenderTable *t = bender_table(1);
    bender_table_put(t, bender_ckeywordv("+"), bender_wrap_cfunction(add_once));
    bender_gcroot(bender_wrap_table(t));
    seed_values(s, 5, 0.25);
    for (int m = 0; m < 3; m++) {
        attach(m); f[m] = spawn(m, 0, s);
        bender_vm.quantum = 1; bender_vm.quantum_inherit = 2;
        assert(bender_continue(f[m], bender_wrap_nil(), out + m) == BENDER_SIGNAL_INTERRUPT);
        assert(pc_of(f[m]) == 7);
    }
    same_parked(f[0], f[1]); same_parked(f[0], f[2]);
    for (int m = 0; m < 3; m++)
        slots(f[m])[2] = bad ? bender_cstringv("bad accumulator") : bender_wrap_table(t);
    bender_collect();
    for (int m = 0; m < 3; m++) {
        overloads = 0; bender_vm.quantum = 0;
        BenderSignal sig = bender_continue(f[m], bender_wrap_nil(), out + m);
        assert(sig == (bad ? BENDER_SIGNAL_ERROR : BENDER_SIGNAL_OK));
        assert(overloads == (bad ? 0 : 1));
        if (bad) assert(pc_of(f[m]) == 5);
    }
    same_value(out[0], out[1]); same_value(out[0], out[2]);
    if (bad) { same_parked(f[0], f[1]); same_parked(f[0], f[2]); }
    for (int m = 0; m < 3; m++) release(f[m]);
    bender_gcunroot(bender_wrap_table(t));
}
#endif
static void vm_tests(void) {
    Bender s[6];
    const double ns[] = {0.0, -0.0, 1, 4, 4.5, -1, NAN, -INFINITY};
    const double scales[] = {0.0, -0.0, 0.25, -0.5, 1e100, INFINITY, -INFINITY, NAN};
    for (size_t i = 0; i < sizeof ns / sizeof *ns; i++)
        for (size_t j = 0; j < sizeof scales / sizeof *scales; j++) {
            seed_values(s, ns[i], scales[j]); vm_case(0, s, 0, 0, -1, 0);
        }
    for (int entry = 0; entry < 9; entry++) {
        seed_values(s, 4, -0.25); s[3] = bender_wrap_number(1);
        s[4] = bender_wrap_true(); s[5] = bender_wrap_number(-0.0);
        vm_case(entry, s, 0, 0, -1, 0);
    }
    for (int budget = 1; budget <= 2; budget++) {
        seed_values(s, 12, 0.25); vm_case(0, s, budget, 0, -1, 0);
    }
    seed_values(s, 5, -0.25); vm_case(0, s, 2, 1, -1, 0);
    for (int slot = 0; slot < 4; slot++) {
        seed_values(s, 2, 0.25); s[slot] = bender_cstringv("bad operand");
        /* LT orders mixed types instead of raising. A string bound with a
         * numeric counter would loop forever, so use equal strings (false).
         * String counter > number bound also takes the zero-trip exit. */
        if (slot == 0) s[3] = s[0];
        vm_case(2, s, 0, 0, slot == 1 ? 4 : slot == 2 ? 5 : -1, 0);
    }
    BenderTable *t = bender_table(1);
    bender_table_put(t, bender_ckeywordv("+"), bender_wrap_cfunction(add_once));
    bender_gcroot(bender_wrap_table(t));
    seed_values(s, 2, 0.25); s[2] = bender_wrap_table(t);
    vm_case(2, s, 0, 0, -1, 1);
    bender_gcunroot(bender_wrap_table(t));
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    parked_mutation(0); parked_mutation(1);
#endif
    region_allowed = 0;
    uint64_t before = region_entries;
    seed_values(s, 4, -0.0); vm_case(0, s, 0, 0, -1, 0);
    assert(region_entries == before); region_allowed = 1;
    puts("weighted VM/control/resident: numeric bits, all entry PCs, interruption+GC, errors and overload-once passed");
}
int main(void) {
    bender_init(); bender_vm.quantum = 0;
    assert(nx_200_code.length == 9 && nx_200_code.slotcount == 6 && nx_200_code.arity == 2);
    assert(nx_201_code.length == 9 && nx_201_code.slotcount == 6 && nx_201_code.arity == 2);
    assert(!memcmp(nx_200_code.words, nx_201_code.words, 9 * sizeof(uint32_t)));
    for (int m = 0; m < 3; m++) functions[m] = assembled(&nx_200_code);
    /* Descriptor attachment must still reject exact-shape/word mutations. */
    assert(bender_native_matches(functions[2]->def, &nx_200_code));
    uint32_t saved = functions[2]->def->bytecode[4];
    functions[2]->def->bytecode[4] ^= 1u << 16;
    assert(!bender_native_register(functions[2], &nx_200_code));
    assert(!functions[2]->def->native_code);
    functions[2]->def->bytecode[4] = saved;
    direct_tests(); vm_tests();
    assert(region_entries > 0 && nx_200_entries > 0 && nx_201_entries > 0);
    printf("weighted activation: raw-entries=%llu resident=%llu control=%llu raw-pc4=%llu\n",
           (unsigned long long)region_entries, (unsigned long long)nx_200_entries,
           (unsigned long long)nx_201_entries, (unsigned long long)retired[4]);
    for (int m = 0; m < 3; m++) bender_gcunroot(bender_wrap_function(functions[m]));
    bender_deinit(); return 0;
}
