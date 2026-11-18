/* AI-authored exact-source tuple-read differential. Correctness only. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BenderFunction *target;
static uint64_t hooks;
static void tuple_hook(BenderFiber *f, BenderFuncDef *d, int pc) {
    assert(pc == 2);
    if (target && d == target->def) {
        assert(bender_fiber_frame(f)->func == target);
        hooks++;
    }
}
#define BENDER_NATIVE_TUPLE_READ_HOOK(pc) tuple_hook(f,d,pc)
#include RESIDENT_C
#include GENERIC_C
#ifdef PIPELINE_C
#include PIPELINE_C
#endif

#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_TUPLE_READ) || BENDER_NATIVE_TUPLE_READ)
#define EXPECT_RESIDENT 1
#else
#define EXPECT_RESIDENT 0
#endif

static const BenderNativeCode *codes[2] = {&nx_910_code, &nx_900_code};
static Bender *slots(BenderFiber *f) { return f->data + f->frame; }
static int pc_of(BenderFiber *f) {
    BenderStackFrame *x = bender_fiber_frame(f);
    return (int)(x->pc - x->func->def->bytecode);
}
static void same_value(Bender a, Bender b) {
    assert(bender_type(a) == bender_type(b));
    if (bender_checktype(a, BENDER_NUMBER)) {
        double x = bender_unwrap_number(a), y = bender_unwrap_number(b);
        assert(!memcmp(&x, &y, sizeof x));
    } else assert(bender_equals(a, b));
}
static void same_state(BenderFiber *a, BenderFiber *b) {
    assert(pc_of(a) == pc_of(b) && a->flags == b->flags);
    assert(a->frame == b->frame && a->stackstart == b->stackstart && a->stacktop == b->stacktop);
    for (int i = 0; i < target->def->slotcount; i++) same_value(slots(a)[i], slots(b)[i]);
}
static char *read_source(const char *p) {
    FILE *fp = fopen(p, "rb"); assert(fp && !fseek(fp, 0, SEEK_END));
    long n = ftell(fp); assert(n >= 0); rewind(fp);
    char *s = malloc((size_t)n + 1); assert(s && fread(s, 1, (size_t)n, fp) == (size_t)n);
    fclose(fp); s[n] = 0; return s;
}
static BenderFunction *lookup(BenderTable *e, const char *name) {
    Bender x; assert(bender_resolve(e, bender_csymbol(name), &x));
    assert(bender_checktype(x, BENDER_FUNCTION)); return bender_unwrap_function(x);
}
static BenderTable *load(const char *source) {
    BenderTable *e = bender_core_env(NULL); bender_gcroot(bender_wrap_table(e));
    assert(bender_dostring(e, source, "native-tuple-read.ben", NULL) == BENDER_SIGNAL_OK);
    target = lookup(e, "residency-tuple-fold"); return e;
}
static void identity(const BenderNativeCode *c) {
    BenderFuncDef *d = target->def;
    assert(d->flags == c->flags && d->arity == c->arity && d->slotcount == c->slotcount);
    assert(d->min_arity == c->min_arity && d->max_arity == c->max_arity);
    assert(d->bytecode_length == c->length && d->constants_length == c->constants_length);
    assert(!memcmp(d->bytecode, c->words, (size_t)c->length * sizeof(uint32_t)));
    assert(bender_native_matches(d, c));
}
static Bender tuple(const Bender *v, int32_t n) {
    return bender_wrap_tuple(bender_tuple_n(v, n));
}
static Bender array(const Bender *v, int32_t n) {
    BenderArray *a = bender_array(n); for (int32_t i = 0; i < n; i++) bender_array_push(a, v[i]);
    return bender_wrap_array(a);
}
static BenderFiber *spawn(Bender data, Bender n, int entry) {
    Bender argv[2] = {data, n}; BenderFiber *f = bender_fiber(target, 64, 2, argv); assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    if (entry) {
        slots(f)[2] = bender_wrap_number(0); slots(f)[3] = bender_wrap_number(0);
        slots(f)[4] = bender_wrap_nil(); slots(f)[5] = bender_wrap_nil();
        bender_fiber_frame(f)->pc = target->def->bytecode + entry;
    }
    return f;
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static void attach(int mode) {
    target->def->native_code = NULL;
    if (mode) assert(bender_native_register(target, codes[mode - 1]));
}
static void differential(Bender data, Bender n, int budget, int autosuspend, BenderSignal expected) {
    BenderFiber *f[3]; Bender out[3]; BenderSignal sig[3]; int done = 0, interrupts = 0;
    for (int m = 0; m < 3; m++) f[m] = spawn(data, n, 0);
    for (int resume = 0; resume < 128; resume++) {
        if (autosuspend && !resume) bender_interpreter_interrupt(NULL);
        for (int m = 0; m < 3; m++) {
            attach(m); int q = (budget == 1 && resume) ? 0 : budget;
            bender_vm.quantum = q != 0; bender_vm.quantum_inherit = q;
            sig[m] = bender_continue(f[m], bender_wrap_nil(), out + m);
        }
        if (autosuspend && !resume) bender_interpreter_interrupt_handled(NULL);
        assert(sig[0] == sig[1] && sig[1] == sig[2]);
        if (sig[0] == BENDER_SIGNAL_INTERRUPT) {
            same_state(f[0], f[1]); same_state(f[0], f[2]); assert(pc_of(f[0]) == 7);
            interrupts++; bender_collect(); continue;
        }
        assert(sig[0] == expected);
        if (expected == BENDER_SIGNAL_OK) { same_value(out[0], out[1]); same_value(out[0], out[2]); }
        else { same_state(f[0], f[1]); same_state(f[0], f[2]); }
        done = 1; break;
    }
    assert(done);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    if (budget || autosuspend) assert(interrupts > 0);
#else
    assert(!interrupts);
#endif
    bender_vm.quantum = 0; bender_vm.quantum_inherit = 0;
    for (int m = 0; m < 3; m++) release(f[m]);
}
static void direct_guard(Bender data, double n) {
    BenderFiber *a = spawn(data, bender_wrap_number(n), 2), *b = spawn(data, bender_wrap_number(n), 2);
    uint32_t *pa = target->def->bytecode + 2, *pb = pa; uint64_t before = hooks;
    BenderNativeStep sa = codes[0]->execute(a, target->def, &pa);
    BenderNativeStep sb = codes[1]->execute(b, target->def, &pb);
    assert(sa == BENDER_NATIVE_VM && sb == BENDER_NATIVE_VM && pa == pb);
    assert(hooks == before); same_state(a, b); release(a); release(b);
}
static void direct_nonfinite(Bender data) {
    BenderFiber *a = spawn(data, bender_wrap_number(2), 2), *b = spawn(data, bender_wrap_number(2), 2);
    uint32_t *pa = target->def->bytecode + 2, *pb = pa;
    BenderNativeStep sa = codes[1]->execute(a, target->def, &pa);
    BenderNativeStep sb = codes[0]->execute(b, target->def, &pb);
    assert(sa == BENDER_NATIVE_VM && sb == BENDER_NATIVE_VM);
    if (EXPECT_RESIDENT) {
        /* The resident boundary exposes the second ADD's committed overflow;
         * the generic executor may legally run through the later return. */
        assert(pa == target->def->bytecode + 6);
        assert(isinf(bender_unwrap_number(slots(a)[3])));
        same_value(slots(a)[2], bender_wrap_number(1));
        same_value(slots(a)[5], bender_wrap_number(DBL_MAX));
    } else {
        assert(pa == pb); same_state(a, b);
    }
    release(a); release(b);
}
static void direct_nonnumeric(Bender data, Bender bad) {
    BenderFiber *a = spawn(data, bender_wrap_number(2), 2); uint32_t *pc = target->def->bytecode + 2;
    assert(codes[1]->execute(a, target->def, &pc) == BENDER_NATIVE_VM);
    if (EXPECT_RESIDENT) {
        assert(pc == target->def->bytecode + 5);
        same_value(slots(a)[2], bender_wrap_number(1));
        same_value(slots(a)[3], bender_wrap_number(1));
        same_value(slots(a)[5], bad);
    }
    release(a);
}
static void cases(void) {
    Bender nums[] = {bender_wrap_number(1), bender_wrap_number(-0.0), bender_wrap_number(3), bender_wrap_number(4)};
    Bender bad[] = {bender_wrap_number(1), bender_wrap_string(bender_cstring("x")), bender_wrap_number(3)};
    Bender huge[] = {bender_wrap_number(DBL_MAX), bender_wrap_number(DBL_MAX)};
    Bender special[] = {bender_wrap_number(INFINITY), bender_wrap_number(-INFINITY), bender_wrap_number(NAN)};
    Bender t = tuple(nums, 4), shortt = tuple(nums, 1), mt = array(nums, 4), badt = tuple(bad, 3);
    bender_gcroot(t); bender_gcroot(shortt); bender_gcroot(mt); bender_gcroot(badt);
    differential(t, bender_wrap_number(0), 0, 0, BENDER_SIGNAL_OK);
    differential(t, bender_wrap_number(4), 0, 0, BENDER_SIGNAL_OK);
    differential(mt, bender_wrap_number(4), 0, 0, BENDER_SIGNAL_OK);
    differential(badt, bender_wrap_number(3), 0, 0, BENDER_SIGNAL_ERROR);
    differential(tuple(special, 3), bender_wrap_number(3), 0, 0, BENDER_SIGNAL_OK);
    differential(shortt, bender_wrap_number(2), 0, 0, BENDER_SIGNAL_ERROR);
    differential(t, bender_wrap_number(1.5), 0, 0, BENDER_SIGNAL_OK);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    differential(t, bender_wrap_number(4), 1, 0, BENDER_SIGNAL_OK);
    differential(t, bender_wrap_number(4), 2, 0, BENDER_SIGNAL_OK);
    differential(t, bender_wrap_number(4), 2, 1, BENDER_SIGNAL_OK);
#endif
    direct_guard(mt, 4); direct_guard(t, 1.5); direct_guard(t, INFINITY); direct_guard(shortt, 2);
    direct_nonnumeric(badt, bad[1]); direct_nonfinite(tuple(huge, 2));
    bender_gcunroot(badt); bender_gcunroot(mt); bender_gcunroot(shortt); bender_gcunroot(t);
}
#ifdef PIPELINE_C
static void pipeline(const char *source) {
    BenderTable *e = load(source); uint64_t before = hooks; native_init(e);
    BenderFunction *caller = lookup(e, "residency-tuple-source-caller");
    BenderFiber *f = bender_fiber(caller, 64, 0, NULL); Bender out; assert(f); bender_gcroot(bender_wrap_fiber(f));
    assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK); same_value(out, bender_wrap_true());
    assert(target->def->native_code); assert((hooks > before) == EXPECT_RESIDENT);
    release(f); bender_gcunroot(bender_wrap_table(e));
}
#endif
int main(int argc, char **argv) {
    assert(argc == 2); char *source = read_source(argv[1]); bender_init();
    bender_vm.quantum = 0; bender_vm.quantum_inherit = 0;
    BenderTable *e = load(source); identity(codes[0]); identity(codes[1]); cases();
    assert((hooks > 0) == EXPECT_RESIDENT); target->def->native_code = NULL;
#ifdef PIPELINE_C
    pipeline(source);
#endif
    bender_gcunroot(bender_wrap_table(e)); free(source); bender_deinit();
    puts("tuple-read exact-source correctness passed"); return 0;
}
