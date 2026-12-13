/* AI-authored scratch probe (not for merge): the core of design Step 1, an
 * inline light-frame direct call. bottom-up-tree and item-check of
 * binarytrees are written as the generator would emit them under the
 * light-frame ABI: a real VM frame pushed inline per call (header, args, nil
 * fill), the caller pc committed, write-through of tagged values into frame
 * slots, a cached poll per call edge, an inline GC-due test after each call
 * and allocation with an in-place collection, the inline barrier on put,
 * tag/bounds guards, a depth cap, and the VM pointer passed in a context
 * (no TLS per call). Guard failures panic here (the real tier exits to the
 * VM). Mode "vm" runs the same script with the Bender functions only. */
#include <bender.h>
#include "nanbox_inline.h"
#include <bender-native-inline.h>
#include "state.h"
#ifndef BENDER_UNLIKELY
#define BENDER_UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif
#define bender_stack_frame(s) ((BenderStackFrame *)((s) - BENDER_FRAME_SIZE))
void bender_gc_barrier(void *obj, Bender value);
void bender_fiber_setcapacity(BenderFiber *fiber, int32_t n);
int bender_quantum_refill_vm(BenderFiber *f);
#include "quantum_auto.h"
static unsigned long g_trips, g_refills;
#include "gc_fast.h"
#include "vm_gc_gate_impl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    BenderFiber *f;
    BenderVM *vm;
    BenderNativePollCache pc;
    BenderFunction *but, *ic;
    int depth;
} Cx;

static BenderFunction *g_but, *g_ic;

#define LF_DEPTH_MAX 10000

static inline Bender *lf_frame(BenderFiber *f) { return f->data + f->frame; }

/* Inline light-frame push for a fixed-arity, no-env, 1-arg callee. */
static inline void lf_push1(Cx *cx, BenderFunction *fn, Bender a, uint32_t *callpc) {
    BenderFiber *f = cx->f;
    bender_stack_frame(f->data + f->frame)->pc = callpc;      /* commit caller pc */
    int32_t slots = fn->def->slotcount;
    int32_t base = f->stackstart;
    int32_t top = base + slots + BENDER_FRAME_SIZE;
    if (BENDER_UNLIKELY(top > f->capacity || f->stacktop > f->maxstack ||
                        cx->depth >= LF_DEPTH_MAX))
        bender_panic("probe: light-frame slow path not implemented");
    Bender *d = f->data;
    d[base] = a;
    for (int32_t i = 1; i < slots; i++) d[base + i] = bender_wrap_nil();
    BenderStackFrame *h = (BenderStackFrame *)(d + base - BENDER_FRAME_SIZE);
    h->prevframe = f->frame;
    h->pc = fn->def->bytecode;
    h->func = fn;
    h->env = NULL;
    h->flags = 0;
    f->frame = base;
    f->stacktop = f->stackstart = top;
    cx->depth++;
}

static inline void lf_pop(Cx *cx) {
    BenderFiber *f = cx->f;
    BenderStackFrame *h = bender_stack_frame(f->data + f->frame);
    f->stacktop = f->stackstart = f->frame;
    f->frame = h->prevframe;
    cx->depth--;
}

static inline void lf_gc_gate(Cx *cx) {
    if (BENDER_UNLIKELY(vm_gc_due_at(cx->vm, cx->f))) bender_native_maybe_collect();
}

/* A tripped poll: the uncontested in-place refill the VM's own quantum exit
 * tries first; anything else is where the real tier would unwind. */
__attribute__((noinline)) static void lf_trip(Cx *cx) {
    g_trips++;
    if (bender_quantum_refill_vm(cx->f)) { g_refills++; return; }
    if (!bender_atomic_load_relaxed(&cx->vm->auto_suspend)) { cx->vm->quantum_remaining = bender_quantum_fresh_budget(); return; }
    bender_panic("probe: contested interrupt (real tier unwinds here)");
}

static inline Bender lf_new2(void) {
    Bender nils[2] = {bender_wrap_nil(), bender_wrap_nil()};
    return bender_wrap_array(bender_array_n(nils, 2));
}

static Bender lf_but(Cx *cx, double depth);
static double lf_ic(Cx *cx, Bender tree);

/* (defn bottom-up-tree [depth] ...) ; slot 0 depth, slot 1 node */
static Bender lf_but(Cx *cx, double depth) {
    uint32_t *bc = cx->but->def->bytecode;
    if (depth == 0) {
        Bender leaf = lf_new2();             /* tail call array/new-filled 2 nil */
        lf_frame(cx->f)[1] = leaf;
        lf_gc_gate(cx);
        return leaf;
    }
    Bender node = lf_new2();
    lf_frame(cx->f)[1] = node;               /* write-through: rooted */
    lf_gc_gate(cx);
    for (int k = 0; k < 2; k++) {
        if (bender_native_poll_cached(&cx->pc, 1)) lf_trip(cx);
        lf_push1(cx, cx->but, bender_wrap_number(depth - 1), bc + 8 + 6 * k);
        Bender sub = lf_but(cx, depth - 1);
        lf_pop(cx);
        BenderArray *a = bender_unwrap_array(node);  /* node still in s[1] */
        a->data[k] = sub;                     /* proven: own fresh 2-array */
        bender_gc_barrier_value(a, sub);
        lf_gc_gate(cx);
    }
    return node;
}

/* (defn item-check [tree] ...) */
static double lf_ic(Cx *cx, Bender tree) {
    uint32_t *bc = cx->ic->def->bytecode;
    if (BENDER_UNLIKELY(!bender_checktype(tree, BENDER_ARRAY))) bender_panic("probe: guard");
    BenderArray *a = bender_unwrap_array(tree);
    if (BENDER_UNLIKELY(a->count < 2)) bender_panic("probe: bounds");
    Bender l = a->data[0];
    if (!bender_truthy(l)) return 1.0;
    double r = 1.0;
    for (int k = 0; k < 2; k++) {
        Bender c = a->data[k];
        if (bender_native_poll_cached(&cx->pc, 1)) lf_trip(cx);
        lf_push1(cx, cx->ic, c, bc + 4 + 4 * k);
        double v = lf_ic(cx, c);
        lf_pop(cx);
        lf_gc_gate(cx);
        a = bender_unwrap_array(lf_frame(cx->f)[0]); /* re-derive from slot */
        r += v;
    }
    return r;
}


#ifdef LF_TAGGED
/* Tagged generic copy (Step 1 shape): Bender params/returns, tag checks,
 * boxing at every boundary. */
static Bender lf_but_t(Cx *cx, Bender dv) {
    uint32_t *bc = cx->but->def->bytecode;
    if (BENDER_UNLIKELY(!bender_checktype(dv, BENDER_NUMBER))) bender_panic("probe: guard");
    double depth = bender_unwrap_number(dv);
    if (depth == 0) {
        Bender leaf = lf_new2();
        lf_frame(cx->f)[1] = leaf;
        lf_gc_gate(cx);
        return leaf;
    }
    Bender node = lf_new2();
    lf_frame(cx->f)[1] = node;
    lf_gc_gate(cx);
    for (int k = 0; k < 2; k++) {
        Bender sv = lf_frame(cx->f)[0];
        if (BENDER_UNLIKELY(!bender_checktype(sv, BENDER_NUMBER))) bender_panic("probe: guard");
        Bender arg = bender_wrap_number(bender_unwrap_number(sv) - 1);
        lf_frame(cx->f)[2] = arg;
        if (bender_native_poll_cached(&cx->pc, 1)) lf_trip(cx);
        lf_push1(cx, cx->but, arg, bc + 8 + 6 * k);
        Bender sub = lf_but_t(cx, arg);
        lf_pop(cx);
        lf_frame(cx->f)[3] = sub;
        Bender nv = lf_frame(cx->f)[1];
        if (BENDER_UNLIKELY(!bender_checktype(nv, BENDER_ARRAY))) bender_panic("probe: guard");
        BenderArray *a = bender_unwrap_array(nv);
        if (BENDER_UNLIKELY((uint32_t)k >= (uint32_t)a->count)) bender_panic("probe: bounds");
        a->data[k] = sub;
        bender_gc_barrier_value(a, sub);
        lf_gc_gate(cx);
    }
    return node;
}
static Bender lf_ic_t(Cx *cx, Bender tree) {
    uint32_t *bc = cx->ic->def->bytecode;
    if (BENDER_UNLIKELY(!bender_checktype(tree, BENDER_ARRAY))) bender_panic("probe: guard");
    BenderArray *a = bender_unwrap_array(tree);
    if (BENDER_UNLIKELY(a->count < 1)) bender_panic("probe: bounds");
    Bender l = a->data[0];
    lf_frame(cx->f)[1] = l;
    if (!bender_truthy(l)) return bender_wrap_number(1.0);
    Bender acc = bender_wrap_number(1.0);
    for (int k = 0; k < 2; k++) {
        Bender t = lf_frame(cx->f)[0];
        if (BENDER_UNLIKELY(!bender_checktype(t, BENDER_ARRAY))) bender_panic("probe: guard");
        a = bender_unwrap_array(t);
        if (BENDER_UNLIKELY((uint32_t)k >= (uint32_t)a->count)) bender_panic("probe: bounds");
        Bender c = a->data[k];
        lf_frame(cx->f)[2 + k] = c;
        if (bender_native_poll_cached(&cx->pc, 1)) lf_trip(cx);
        lf_push1(cx, cx->ic, c, bc + 4 + 4 * k);
        Bender v = lf_ic_t(cx, c);
        lf_pop(cx);
        lf_frame(cx->f)[4 + k] = v;
        lf_gc_gate(cx);
        if (BENDER_UNLIKELY(!bender_checktype(v, BENDER_NUMBER) || !bender_checktype(acc, BENDER_NUMBER))) bender_panic("probe: guard");
        acc = bender_wrap_number(bender_unwrap_number(acc) + bender_unwrap_number(v));
        lf_frame(cx->f)[6] = acc;
    }
    return acc;
}
#endif

static void lf_cx_init(Cx *cx) {
    memset(cx, 0, sizeof *cx);
    cx->f = bender_vm.fiber;
    cx->vm = &bender_vm;
    cx->but = g_but;
    cx->ic = g_ic;
    BenderNativePollCache init = BENDER_NATIVE_POLL_CACHE_INIT;
    cx->pc = init;
}

/* (lf/check depth) == (item-check (bottom-up-tree depth)) */
static Bender cfun_check(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    double d = bender_getnumber(argv, 0);
    Cx cx;
    lf_cx_init(&cx);
    /* Ensure stack room once (the real tier has an inline slow path). */
    if (cx.f->capacity < cx.f->stackstart + 4096) bender_fiber_setcapacity(cx.f, cx.f->stackstart + 8192);
    lf_push1(&cx, g_but, argv[0], NULL);
#ifdef LF_TAGGED
    (void) d;
    Bender t = lf_but_t(&cx, argv[0]);
    lf_pop(&cx);
    lf_push1(&cx, g_ic, t, NULL);
    Bender rv = lf_ic_t(&cx, t);
    lf_pop(&cx);
    return rv;
#else
    Bender t = lf_but(&cx, d);
    lf_pop(&cx);
    /* keep t rooted across item-check: it is passed as slot 0 */
    lf_push1(&cx, g_ic, t, NULL);
    double r = lf_ic(&cx, t);
    lf_pop(&cx);
    return bender_wrap_number(r);
#endif
}

static Bender cfun_setup(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 2);
    g_but = bender_getfunction(argv, 0);
    g_ic = bender_getfunction(argv, 1);
    bender_gcroot(argv[0]);
    bender_gcroot(argv[1]);
    return bender_wrap_nil();
}

static const BenderReg regs[] = {
    {"lf/check", cfun_check, NULL},
    {"lf/setup", cfun_setup, NULL},
    {NULL, NULL, NULL}
};

static char *slurp(const char *p) {
    FILE *fp = fopen(p, "rb");
    if (!fp) { perror(p); exit(1); }
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *b = malloc(n + 1);
    if (fread(b, 1, n, fp) != (size_t) n) exit(1);
    b[n] = 0;
    fclose(fp);
    return b;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: lf script.ben\n"); return 2; }
    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_cfuns(env, NULL, regs);
    char *src = slurp(argv[1]);
    Bender out;
    int status = bender_dostring(env, src, argv[1], &out);
    fprintf(stderr, "probe trips=%lu refills=%lu\n", g_trips, g_refills);
    bender_deinit();
    return status;
}
