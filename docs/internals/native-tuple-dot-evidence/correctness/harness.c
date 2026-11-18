/* AI-authored exact-source tuple-dot differential. Correctness only. */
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
#define BENDER_NATIVE_TUPLE_DOT_HOOK(pc) tuple_hook(f,d,pc)
#include RESIDENT_C
#include GENERIC_C
#ifdef PIPELINE_C
#include PIPELINE_C
#endif

#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_TUPLE_DOT) || BENDER_NATIVE_TUPLE_DOT)
#define EXPECT_RESIDENT 1
#else
#define EXPECT_RESIDENT 0
#endif

static const BenderNativeCode *codes[2] = {&nx_920_code, &nx_930_code};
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
    assert(bender_dostring(e, source, "native-tuple-dot.ben", NULL) == BENDER_SIGNAL_OK);
    target = lookup(e, "residency-tuple-dot"); return e;
}
static void identity(const BenderNativeCode *c) {
    BenderFuncDef *d = target->def;
    assert(d->flags == c->flags && d->arity == c->arity && d->slotcount == c->slotcount);
    assert(d->min_arity == c->min_arity && d->max_arity == c->max_arity);
    assert(d->bytecode_length == c->length && d->constants_length == c->constants_length);
    assert(!memcmp(d->bytecode, c->words, (size_t)c->length * sizeof(uint32_t)));
    assert(bender_native_matches(d, c));
}
static Bender tuple(const Bender *v, int32_t n) { return bender_wrap_tuple(bender_tuple_n(v, n)); }
static Bender array(const Bender *v, int32_t n) {
    BenderArray *a = bender_array(n); for (int32_t i = 0; i < n; i++) bender_array_push(a, v[i]);
    return bender_wrap_array(a);
}
static BenderFiber *spawn(Bender lhs, Bender rhs, Bender n, int entry) {
    Bender argv[3] = {lhs, rhs, n}; BenderFiber *f = bender_fiber(target, 64, 3, argv); assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    if (entry) {
        slots(f)[3] = bender_wrap_number(0); slots(f)[4] = bender_wrap_number(0);
        slots(f)[6] = bender_wrap_nil(); slots(f)[7] = bender_wrap_nil(); slots(f)[8] = bender_wrap_nil();
        bender_fiber_frame(f)->pc = target->def->bytecode + entry;
    }
    return f;
}
static void release(BenderFiber *f) { bender_gcunroot(bender_wrap_fiber(f)); }
static void attach(int mode) { target->def->native_code = NULL; if (mode) assert(bender_native_register(target, codes[2 - mode])); }
static void differential(Bender lhs, Bender rhs, Bender n, int budget, int autosuspend, BenderSignal expected) {
    BenderFiber *f[3]; Bender out[3]; BenderSignal sig[3]; int done = 0, interrupts = 0;
    for (int m = 0; m < 3; m++) f[m] = spawn(lhs, rhs, n, 0);
    for (int resume = 0; resume < 128; resume++) {
        if (autosuspend && !resume) bender_interpreter_interrupt(NULL);
        for (int m = 0; m < 3; m++) { attach(m); int q = (budget == 1 && resume) ? 0 : budget;
            bender_vm.quantum = q != 0; bender_vm.quantum_inherit = q;
            sig[m] = bender_continue(f[m], bender_wrap_nil(), out + m); }
        if (autosuspend && !resume) bender_interpreter_interrupt_handled(NULL);
        assert(sig[0] == sig[1] && sig[1] == sig[2]);
        if (sig[0] == BENDER_SIGNAL_INTERRUPT) { same_state(f[0], f[1]); same_state(f[0], f[2]); assert(pc_of(f[0]) == 9); interrupts++; bender_collect(); continue; }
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
    bender_vm.quantum = 0; bender_vm.quantum_inherit = 0; for (int m = 0; m < 3; m++) release(f[m]);
}
static void frontier(Bender lhs, Bender rhs, int n, int pc, int i,
                     Bender left, Bender right, Bender product, double total) {
    if (!EXPECT_RESIDENT) return;
    BenderFiber *f = spawn(lhs, rhs, bender_wrap_number(n), 2);
    uint32_t *next = target->def->bytecode + 2;
    Bender expected[] = {lhs, rhs, bender_wrap_number(n), bender_wrap_number(i),
                         bender_wrap_number(total), bender_wrap_true(), left, right, product};
    const int flags = f->flags, frame = f->frame, top = f->stacktop, start = f->stackstart;
    const BenderStackFrame saved = *bender_fiber_frame(f);
    uint64_t retired[11];
    memcpy(retired, nx_920_retired, sizeof retired);
    uint64_t before = hooks;
    assert(codes[0]->execute(f, target->def, &next) == BENDER_NATIVE_VM);
    assert(hooks == before + 1 && next == target->def->bytecode + pc);
    assert(f->flags == flags && f->frame == frame && f->stacktop == top && f->stackstart == start);
    const BenderStackFrame *actual = bender_fiber_frame(f);
    assert(actual->pc == saved.pc && actual->func == saved.func && actual->env == saved.env &&
           actual->flags == saved.flags && actual->prevframe == saved.prevframe);
    assert(bender_unwrap_tuple(slots(f)[0]) == bender_unwrap_tuple(lhs));
    assert(bender_unwrap_tuple(slots(f)[1]) == bender_unwrap_tuple(rhs));
    for (int k = 0; k < 9; k++) same_value(slots(f)[k], expected[k]);
    for (int k = 0; k < 11; k++) {
        uint64_t completed = (k >= 2 && k <= 9) ? (uint64_t)i : 0;
        uint64_t current = k >= 2 && k < pc;
        assert(nx_920_retired[k] - retired[k] == completed + current);
    }
    release(f);
}

static void zero_trip(Bender data) {
    BenderFiber *f = spawn(data, data, bender_wrap_number(0), 2);
    uint32_t *next = target->def->bytecode + 2;
    slots(f)[3] = bender_wrap_number(-0.0);
    slots(f)[4] = bender_wrap_number(-0.0);
    for (int i = 6; i <= 8; i++) slots(f)[i] = data;
    assert(codes[0]->execute(f, target->def, &next) == BENDER_NATIVE_VM);
    assert(next == target->def->bytecode + 10);
    same_value(slots(f)[3], bender_wrap_number(-0.0));
    same_value(slots(f)[4], bender_wrap_number(-0.0));
    same_value(slots(f)[5], bender_wrap_false());
    for (int i = 6; i <= 8; i++) same_value(slots(f)[i], data);
    release(f);
}
static void cases(void) {
    Bender a[] = {bender_wrap_number(1), bender_wrap_number(-0.0), bender_wrap_number(3), bender_wrap_number(4)};
    Bender b[] = {bender_wrap_number(2), bender_wrap_number(2), bender_wrap_number(-1), bender_wrap_number(0.5)};
    Bender badl[] = {bender_wrap_number(1), bender_wrap_string(bender_cstring("x")), bender_wrap_number(3)};
    Bender badr[] = {bender_wrap_number(1), bender_wrap_number(2), bender_wrap_string(bender_cstring("y"))};
    Bender huge[] = {bender_wrap_number(DBL_MAX), bender_wrap_number(DBL_MAX)};
    Bender ones[] = {bender_wrap_number(1), bender_wrap_number(1)};
    Bender special[] = {bender_wrap_number(INFINITY), bender_wrap_number(NAN)};
    Bender t = tuple(a,4), u = tuple(b,4), shortt = tuple(a,1), arr = array(a,4), bl = tuple(badl,3), br = tuple(badr,3);
    bender_gcroot(t); bender_gcroot(u); bender_gcroot(shortt); bender_gcroot(arr); bender_gcroot(bl); bender_gcroot(br);
    differential(t,u,bender_wrap_number(0),0,0,BENDER_SIGNAL_OK); differential(t,u,bender_wrap_number(4),0,0,BENDER_SIGNAL_OK);
    differential(arr,u,bender_wrap_number(4),0,0,BENDER_SIGNAL_OK); differential(bl,br,bender_wrap_number(3),0,0,BENDER_SIGNAL_ERROR);
    differential(t,u,bender_wrap_number(1.5),0,0,BENDER_SIGNAL_OK); differential(shortt,u,bender_wrap_number(2),0,0,BENDER_SIGNAL_ERROR);
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    differential(t,u,bender_wrap_number(4),1,0,BENDER_SIGNAL_OK); differential(t,u,bender_wrap_number(4),2,0,BENDER_SIGNAL_OK); differential(t,u,bender_wrap_number(4),2,1,BENDER_SIGNAL_OK);
#endif
    Bender h = tuple(huge, 2), o = tuple(ones, 2), sp = tuple(special, 2);
    bender_gcroot(h); bender_gcroot(o); bender_gcroot(sp);
    zero_trip(t); differential(t,t,bender_wrap_number(4),0,0,BENDER_SIGNAL_OK);
    differential(u,bl,bender_wrap_number(3),0,0,BENDER_SIGNAL_ERROR);
    differential(u,shortt,bender_wrap_number(2),0,0,BENDER_SIGNAL_ERROR);
    differential(h,u,bender_wrap_number(2),0,0,BENDER_SIGNAL_OK);
    differential(h,o,bender_wrap_number(2),0,0,BENDER_SIGNAL_OK);
    differential(sp,o,bender_wrap_number(2),0,0,BENDER_SIGNAL_OK);
    frontier(bl,br,3,6,1,badl[1],badr[1],bender_wrap_number(1),1);
    frontier(u,bl,3,6,1,b[1],badl[1],bender_wrap_number(2),2);
    frontier(h,u,2,7,0,huge[0],b[0],bender_wrap_number(INFINITY),0);
    frontier(h,o,2,8,1,huge[1],ones[1],huge[1],INFINITY);
    frontier(sp,o,2,6,0,special[0],ones[0],bender_wrap_nil(),0);
    bender_gcunroot(sp); bender_gcunroot(o); bender_gcunroot(h);
    bender_gcunroot(br); bender_gcunroot(bl); bender_gcunroot(arr); bender_gcunroot(shortt); bender_gcunroot(u); bender_gcunroot(t);
}
#ifdef PIPELINE_C
static void pipeline(const char *source) { BenderTable *e=load(source); uint64_t before=hooks; native_init(e); BenderFunction *c=lookup(e,"residency-tuple-dot-source-caller"); BenderFiber *f=bender_fiber(c,64,0,NULL); Bender out; assert(f); bender_gcroot(bender_wrap_fiber(f)); assert(bender_continue(f,bender_wrap_nil(),&out)==BENDER_SIGNAL_OK); assert(bender_checktype(out,BENDER_BOOLEAN)&&bender_unwrap_boolean(out)); assert(target->def->native_code); assert((hooks>before)==EXPECT_RESIDENT); release(f); bender_gcunroot(bender_wrap_table(e)); }
#endif
int main(int argc,char **argv) { assert(argc==2); char *source=read_source(argv[1]); bender_init(); bender_vm.quantum=0; bender_vm.quantum_inherit=0; BenderTable *e=load(source); identity(codes[0]); identity(codes[1]); cases(); assert((hooks>0)==EXPECT_RESIDENT); target->def->native_code=NULL;
#ifdef PIPELINE_C
    pipeline(source);
#endif
    bender_gcunroot(bender_wrap_table(e)); free(source); bender_deinit(); puts("tuple-dot exact-source correctness passed"); return 0; }
