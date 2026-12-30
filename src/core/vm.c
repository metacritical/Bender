/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

#ifndef BENDER_AMALG
#include "bender-features.h"
#include "callprof.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "ev.h"
#include "gc.h"
#include "gc_fast.h"
#include "gc_gen_barrier.h"
#include "symcache.h"
#include "util.h"
#include "vm_superops.h"
#include "vm_tvec.h"
#include "vm_lazy.h"
#include "fn_multi.h"
#include "vm_site_profile.h"
#include "native_return.h"
#include "native_frame.h"
#include "native_registry_internal.h"
#include "vm_native_attach.h"
#include "vm_op_labels.h"
#include "execmem.h"
#include "vm_ushr.h"
#include "fp_order.h"
#include "vm_int_rem.h"
#include <bender-native-private.h>
#endif
#include <bender-native-cfun.h>
#ifndef BENDER_AMALG
#include "native_divide.h"
#include "native_redirect.h"
#include "native_fib_frame.h"
#include "vm_poll_impl.h"
#include "quantum_refill.h"
#include "quantum_auto.h"
#include "vm_clock.h"
#endif
/* AI-authored compile-only collector snapshot seam; absent in production. */
#if defined(BENDER_NATIVE_RETURN_GC_HOOK) || defined(BENDER_NATIVE_EDGE_RETURN_GC_HOOK) || \
    (defined(BENDER_NATIVE_PRIVATE_GATE_HOOK) && !defined(BENDER_PRIVATE_GATE_DEFAULTED))
const int bender_native_vm_gate_hook = 1;
#else
const int bender_native_vm_gate_hook = 0;
#endif
#ifndef BENDER_NATIVE_RETURN_GC_HOOK
#define BENDER_NATIVE_RETURN_GC_HOOK(F, NATIVE, PHASE) ((void)0)
#endif
#ifndef BENDER_NATIVE_PRIVATE_GATE_HOOK
#define BENDER_NATIVE_PRIVATE_GATE_HOOK(F, STAGE, PHASE) ((void)0)
#endif
#ifndef BENDER_NATIVE_PRIVATE_BUDGET_HOOK
#define BENDER_NATIVE_PRIVATE_BUDGET_HOOK(F, PC, LIMIT) ((void)0)
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

/* Virtual registers
 *
 * One instruction word
 * CC | BB | AA | OP
 * DD | DD | DD | OP
 * EE | EE | AA | OP
 */
#define A ((*pc >> 8)  & 0xFF)
#define B ((*pc >> 16) & 0xFF)
#define C (*pc >> 24)
#define D (*pc >> 8)
#define E (*pc >> 16)

/* Signed interpretations of registers */
#define CS (*((int32_t *)pc) >> 24)
/* Unsigned immediate: the C field as 0..255. JINT_SSU opcodes use this
 * so a mask like 0xff (255) is representable, which a signed int8
 * immediate cannot hold. */
#define CU ((*pc) >> 24)
#define DS (*((int32_t *)pc) >> 8)
#define ES (*((int32_t *)pc) >> 16)

/* Branch prediction for hot interpreter paths. Numbers are the common
 * case in ALU ops; GC thresholds rarely trip; errors are cold. */
#if defined(__GNUC__) || defined(__clang__)
#define BENDER_LIKELY(x) __builtin_expect(!!(x), 1)
#define BENDER_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define BENDER_LIKELY(x) (x)
#define BENDER_UNLIKELY(x) (x)
#endif

/* How we dispatch instructions. By default, we use
 * a switch inside an infinite loop. For GCC/clang, we use
 * computed gotos. */
#if defined(__GNUC__) && !defined(__EMSCRIPTEN__) && !defined(BENDER_NO_COMPUTED_GOTOS)
#define BENDER_USE_COMPUTED_GOTOS
#endif

/* Opcode histogram (diagnostic only, -DBENDER_OPCODE_HISTOGRAM). Counts
 * dispatches per opcode and PAIRS of consecutive opcodes, so fusion /
 * superinstruction candidates can be chosen from data rather than
 * guessed. Dumped at exit. Adds two increments per dispatch, so it is
 * never on in a normal build. */
#ifdef BENDER_OPCODE_HISTOGRAM
extern uint64_t bender_oph[256];
extern uint64_t bender_ophp[256][256];
extern int bender_oph_prev;
#define BENDER_OPH_TICK() do { int o_ = (int)(*pc & 0xFF); bender_oph[o_]++;     if (bender_oph_prev >= 0) bender_ophp[bender_oph_prev][o_]++; bender_oph_prev = o_; } while (0)
#else
#define BENDER_OPH_TICK() ((void)0)
#endif

#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_EXECUTORS) && BENDER_NATIVE_TELEMETRY
#define BENDER_DISPATCH_TICK() do { \
    ++bender_vm.native_interp_dispatches; \
    if (bender_vm.work_sites) bender_work_site_tick(func->def, pc, BENDER_WORK_DISPATCH); \
} while (0)
#else
#define BENDER_DISPATCH_TICK() ((void)0)
#endif
/* Interpreted dispatches are counted only once a telemetry image (or a
 * driver) has asked for the work counters (native_registry.c). The flag is
 * read even in a build without the tick: see the nslow notes below. */
#define VM_COUNTING (bender_native_work_counting)

/* AI-authored (P3h): native-entry testing per dispatch. In an executor
 * build every dispatch must branch to the native-entry slow path
 * (vm_native_slow) while the frame's native_here hint is set, or while
 * interpreted dispatches are being counted (the slow path counts). The
 * selector nslow is recomputed by vm_native_sync() after every write of
 * native_here. With computed gotos it is folded into the table index:
 * op_lookup has a second half whose every entry is vm_native_slow, so a
 * dispatch is the plain one plus an OR with a register. All of run_vm's
 * per-instruction computed gotos must stay one identical expression, or
 * clang stops copying the shared dispatch block back into every handler;
 * so the slow path dispatches through a switch (VM_OP_LIST,
 * vm_op_labels.h), not a second computed goto. The former inline slow path
 * at every vm_next() site cost plain bytecode about 6% and the per-dispatch
 * counter store about another 4% (binarytrees). Without computed gotos, or
 * in the diagnostic histogram/site-profile builds, vm_next() tests nslow. */
#ifdef BENDER_USE_COMPUTED_GOTOS
#if defined(BENDER_NATIVE_EXECUTORS) && !defined(BENDER_OPCODE_HISTOGRAM) && \
    !defined(BENDER_TTFX_SITE_PROFILE)
#define VM_NATIVE_INDEXED 1
#define VM_NSLOW 256u
#define VM_LOOKUP_SIZE 512
#else
#define VM_NSLOW 1u
#define VM_LOOKUP_SIZE 256
#endif
#else
#define VM_NSLOW 1u
#endif

#ifdef BENDER_NATIVE_EXECUTORS
/* The optimizer must never know nslow's value, or it folds it into some
 * dispatches (after native_here = 0, say), which are then no longer the one
 * shared expression; hence VM_COUNTING is always a load of a global. Making
 * nslow volatile, or passing it through an empty asm, also lost the
 * replicated dispatch (Apple clang 21). */
#define vm_native_sync() do { \
    nslow = (native_here || VM_COUNTING) ? VM_NSLOW : 0u; \
} while (0)
#define vm_count_tick() do { if (VM_COUNTING) BENDER_DISPATCH_TICK(); } while (0)
#ifdef VM_NATIVE_INDEXED
#define vm_native() ((void)0)
#define vm_native_index() | nslow
#else
#define vm_native() do { if (BENDER_UNLIKELY(nslow)) goto vm_native_slow; } while (0)
#define vm_native_index()
#endif
#else
#define vm_native_sync() ((void)0)
#define vm_count_tick() ((void)0)
#define vm_native() ((void)0)
#define vm_native_index()
#endif

/* VM_OP_LIST must name every opcode (vm_op_labels.h). */
typedef char bender_vm_op_list_complete[
    ((0 VM_OP_LIST(VM_OP_COUNT_ONE)) == JOP_INSTRUCTION_COUNT) ? 1 : -1];

#ifdef BENDER_USE_COMPUTED_GOTOS
#define VM_START() { vm_count_tick(); BENDER_SITE_TICK(first_opcode); goto *op_lookup[first_opcode];
#define VM_END() }
#define VM_OP(op) label_##op :
#define VM_DEFAULT() label_unknown_op:
#define vm_next() do { vm_native(); BENDER_OPH_TICK(); BENDER_SITE_TICK(*pc & 0xFF); goto *op_lookup[(*pc & 0xFF) vm_native_index()]; } while (0)
/* The slow path's dispatch of the instruction at pc. */
#define vm_dispatch_slow() do { BENDER_OPH_TICK(); BENDER_SITE_TICK(*pc & 0xFF); \
    switch (*pc & 0xFF) { VM_OP_LIST(VM_OP_SWITCH_CASE) default: goto label_unknown_op; } } while (0)
#define opcode (*pc & 0xFF)
#else
#define VM_START() uint8_t opcode = first_opcode; vm_count_tick(); for (;;) {BENDER_SITE_TICK(opcode); switch(opcode) {
#define VM_END() }}
#define VM_OP(op) case op :
#define VM_DEFAULT() default:
#define vm_next() vm_native(); opcode = *pc & 0xFF; continue
#define vm_dispatch_slow() opcode = *pc & 0xFF; continue
#endif

#ifdef BENDER_OPCODE_HISTOGRAM
uint64_t bender_oph[256];
uint64_t bender_ophp[256][256];
int bender_oph_prev = -1;
static void bender_oph_dump(void) {
    uint64_t total = 0;
    for (int i = 0; i < 256; i++) total += bender_oph[i];
    if (!total) return;
    fprintf(stderr, "opcode-histogram total=%llu\n", (unsigned long long) total);
    /* singles, descending, top 24 */
    for (int rank = 0; rank < 24; rank++) {
        int best = -1; uint64_t bv = 0;
        for (int i = 0; i < 256; i++) if (bender_oph[i] > bv) { bv = bender_oph[i]; best = i; }
        if (best < 0 || !bv) break;
        fprintf(stderr, "op %d count=%llu pct=%.2f\n", best,
                (unsigned long long) bv, 100.0 * (double) bv / (double) total);
        bender_oph[best] = 0;
    }
    /* consecutive PAIRS, descending, top 24 -- fusion candidates */
    for (int rank = 0; rank < 24; rank++) {
        int ba = -1, bb = -1; uint64_t bv = 0;
        for (int a = 0; a < 256; a++)
            for (int b = 0; b < 256; b++)
                if (bender_ophp[a][b] > bv) { bv = bender_ophp[a][b]; ba = a; bb = b; }
        if (ba < 0 || !bv) break;
        fprintf(stderr, "pair %d,%d count=%llu pct=%.2f\n", ba, bb,
                (unsigned long long) bv, 100.0 * (double) bv / (double) total);
        bender_ophp[ba][bb] = 0;
    }
}
#endif

/* Commit and restore VM state before possible longjmp */
#define vm_commit() do { bender_stack_frame(stack)->pc = pc; } while (0)
#define vm_restore() do { \
    stack = fiber->data + fiber->frame; \
    pc = bender_stack_frame(stack)->pc; \
    func = bender_stack_frame(stack)->func; \
} while (0)
#define vm_return(sig, val) do { \
    bender_vm.return_reg[0] = (val); \
    vm_commit(); \
    return (sig); \
} while (0)
#define vm_return_no_restore(sig, val) do { \
    bender_vm.return_reg[0] = (val); \
    return (sig); \
} while (0)

#ifndef BENDER_AMALG
#include "vm_gc_gate_impl.h"
#endif
#define vm_checkgc_next() maybe_collect(); vm_next()
#define vm_pcnext() pc++; vm_next()
#define vm_checkgc_pcnext() maybe_collect(); vm_pcnext()

/* AI-authored: a tripped quantum poll (interpreter poll site or native
 * executor interrupt exit) jumps to one shared exit in run_vm,
 * vm_quantum_exit: the uncontested refill (quantum_refill.c) may apply the
 * park/turn/resume bookkeeping in place and re-enter exactly as run_vm's
 * resume prologue would; otherwise it suspends with INTERRUPT as before. */
#if defined(BENDER_EV) && !defined(BENDER_NO_INTERPRETER_INTERRUPT)
#define BENDER_VM_QREFILL 1
#define vm_qrefill_or_suspend() goto vm_quantum_exit
#else
#define vm_qrefill_or_suspend() do { \
    fiber->flags |= (BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP); \
    vm_return(BENDER_SIGNAL_INTERRUPT, bender_wrap_nil()); \
} while (0)
#endif

/* Handle certain errors in main vm loop */
#define vm_throw(e) do { vm_commit(); bender_panic(e); } while (0)
#define vm_assert(cond, e) do {if (!(cond)) vm_throw((e)); } while (0)
#define vm_assert_type(X, T) do { \
    if (!(bender_checktype((X), (T)))) { \
        vm_commit(); \
        bender_panicf("expected %T, got %v", (1 << (T)), (X)); \
    } \
} while (0)
#define vm_assert_types(X, TS) do { \
    if (!(bender_checktypes((X), (TS)))) { \
        vm_commit(); \
        bender_panicf("expected %T, got %v", (TS), (X)); \
    } \
} while (0)
#ifdef BENDER_NATIVE_EXECUTORS
/* Flat native-to-native trampoline (defined below, next to the call-enter
 * and native-return primitives it drives). It runs executors back to back
 * across pushed and popped FIBER frames without ever recursing in C, so a
 * chain of native calls still occupies exactly one C frame: no new
 * stack-overflow class, no bender_vm.stackn pressure, no pinned C frame
 * across a yield. On return, the current frame may be a different one than
 * on entry, which is why vm_native_body() (vm_native_attach.h) reloads `func` as well as
 * `stack` and `pc`. */
static BenderNativeStep bender_native_trampoline(BenderFiber *f, BenderFuncDef *d, uint32_t **pc);
/* vm_native_body(), the native entry slow path: vm_native_attach.h. */
#endif

/* Check the teardown guard only when the poll word is nonzero. Teardown
 * turns are unowned (no dormant quantum to arm) and still debit fuel. */
#define vm_suspend_poll_pending() \
    (bender_atomic_load_relaxed(&bender_vm.auto_suspend) && !BENDER_VM_DEFERS_INTERRUPTS())
#define vm_poll_condition(COND) ((COND) && (vm_suspend_poll_pending() || \
    (bender_vm.quantum && --bender_vm.quantum_remaining <= 0)))
BENDER_HOT int bender_native_poll(int condition) {
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    (void)condition;
    return 0;
#else
    return vm_poll_condition(condition);
#endif
}

/* AI-authored (S1-a): see bender.h. Exact poll accounting for inline
 * callee bodies: vm_poll_condition trips when auto_suspend is set or when a
 * decrement reaches zero, so n polls in a row all pass iff auto_suspend is
 * clear and either there is no quantum or more than n remain. */
BENDER_API int bender_native_s1a = 1;
/* Test-only: BENDER_NATIVE_FORCE_DEOPT=1 (read once with the masks) makes
 * every inline identity guard fail, so every inline site takes the
 * ordinary call path -- the differential proof that deopt is exact. */
BENDER_API int bender_native_force_deopt = 0;

BENDER_API int bender_native_poll_room(int32_t n) {
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    (void)n;
    return 1;
#else
    if (vm_suspend_poll_pending()) return 0;
    if (!bender_vm.quantum) return 1;
    return bender_vm.quantum_remaining > n;
#endif
}

BENDER_API void bender_native_poll_consume(int32_t n) {
#ifdef BENDER_NO_INTERPRETER_INTERRUPT
    (void)n;
#else
    if (bender_vm.quantum) bender_vm.quantum_remaining -= n;
#endif
}

BENDER_API int bender_native_inline_ok(BenderFiber *fiber, Bender callee,
                                       const BenderNativeCode *code, int32_t argc) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_force_deopt) return 0;
    if (!bender_checktype(callee, BENDER_FUNCTION)) return 0;
    BenderFunction *fn = bender_unwrap_function(callee);
    BenderFuncDef *def = fn->def;
    /* Identity: the definition carries exactly this descriptor, attached by
     * exact structural match (every bytecode word, primitive constants,
     * arity, flags). Opaque constants are re-read and guarded by the inline
     * body itself. */
    if (NULL == def || def->native_code != code) return 0;
    /* Everything JOP_CALL would do besides running the body must be absent:
     * a trace line, a profile record, a breakpoint, an overflow error. */
    if (fn->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
    if (NULL != bender_vm.profile_table) return 0;
    if (fiber->flags & BENDER_FIBER_BREAKPOINT) return 0;
    if (fiber->stack_overflowed) return 0;
    if (fiber->stacktop > fiber->maxstack) return 0;
    /* Calls made inside the callee check stacktop > maxstack against the
     * callee's frame (stackstart + slotcount + frame header + its pushed
     * arguments, at most 8 in an inline body): require that headroom so no
     * inline body can hide a "stack overflow" the VM would raise. */
    if ((int64_t) fiber->stackstart + def->slotcount + BENDER_FRAME_SIZE + 8 > fiber->maxstack) return 0;
    if (def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                      BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS)) return 0;
    if (def->environments_length != 0) return 0;
    if (argc != def->arity || argc < def->min_arity || argc > def->max_arity) return 0;
    /* Identity proof cached per definition under the code-mutation epoch
     * (state.h): re-proven after any breakpoint write, invalidation or
     * publication, and whenever another descriptor was verified since. */
    if (def->native_verified != code || def->native_inline_epoch == 0 ||
            def->native_inline_epoch != bender_vm.native_code_epoch + 1) {
        if (!bender_native_revalidate(def) || def->native_verified != code) return 0;
        def->native_inline_epoch = bender_vm.native_code_epoch + 1; /* 0 = never */
    }
    return 1;
#else
    (void) fiber; (void) callee; (void) code; (void) argc;
    return 0;
#endif
}

/* Native executors may call an installed FFI alias wrapper directly only
 * under the exact conditions of the VM's alias fast path: function callee,
 * runtime alias marker, no trace hook, no active profiler, matching argc,
 * and a one-constant cfunction body. Return NULL for every other callee so
 * the executor exits at the call PC and ordinary JOP_CALL owns it. */
BENDER_API BenderCFunction bender_native_alias_cfun(Bender callee, int32_t argc) {
    if (!bender_checktype(callee, BENDER_FUNCTION)) return NULL;
    BenderFunction *func = bender_unwrap_function(callee);
    BenderFuncDef *def = func->def;
    if (func->gc.flags & BENDER_FUNCFLAG_TRACE) return NULL;
    if (NULL != bender_vm.profile_table) return NULL;
    if (!(def->flags & BENDER_FUNCDEF_FLAG_FFI_ALIAS)) return NULL;
    if (def->arity != argc) return NULL;
    if (def->constants_length != 1) return NULL;
    if (!bender_checktype(def->constants[0], BENDER_CFUNCTION)) return NULL;
    return bender_unwrap_cfunction(def->constants[0]);
}

/* Enter an already-validated alias wrapper with JOP_CALL's C-frame
 * discipline. The argument stack remains GC-scanned until the wrapper
 * returns; a signature without function arguments does NOT prove that
 * a C function cannot allocate or call back into Bender. */
BENDER_API Bender bender_native_alias_call(BenderFiber *fiber, BenderCFunction cfun,
                                        int32_t argc, uint32_t *pc) {
    bender_stack_frame(fiber->data + fiber->frame)->pc = pc;
    bender_fiber_cframe(fiber, cfun);
    Bender ret = cfun(argc, fiber->data + fiber->frame);
    bender_fiber_popframe(fiber);
    return ret;
}

/* Keep error/panic locations exact when a fast executor operation can
 * raise (notably the generational barrier's strict-heap checks). */
BENDER_API void bender_native_set_pc(BenderFiber *fiber, uint32_t *pc) {
    bender_stack_frame(fiber->data + fiber->frame)->pc = pc;
}

/* AI-authored (S1-b): the VM's GC check for native code outside this file
 * (src/core/native_inline.c tail returns). */
BENDER_API void bender_native_maybe_collect(void) {
    maybe_collect();
}

/* AI-authored (S1-b): 1 exactly when maybe_collect() would collect now --
 * its three triggers (major pressure, the current fiber's scoped minor, the
 * global minor), evaluated without collecting. An executor that stored the
 * result of an ALLOCATING inline call checks this where JOP_CALL would run
 * maybe_collect, and when it is due leaves to the VM after collecting
 * (bender_native_alias_after_call), so collections still happen at the
 * same call boundaries. */
BENDER_API int bender_native_gc_due(void) {
    BenderFiber *f = bender_vm.fiber; BENDER_PRESSURE_SAFE("native");
    return vm_gc_due_at(&bender_vm, f);
}

/* The caller has already stored the result in a scanned frame slot. Do the
 * same GC check as JOP_CALL before leaving the effectful native region.
 * Collection/finalizers and arbitrary C callbacks can invalidate a cached
 * structural verdict, so the next native entry must revalidate all words. */
BENDER_API void bender_native_alias_after_call(void) {
    maybe_collect();
    bender_vm.native_epoch++;
}

/* P10 Phase C forward declarations (recorded after successful pushes). */
static void bender_profile_call(BenderFunction *func, const Bender *argv, int32_t argc);
static void bender_profile_calledge(BenderFunction *func, int32_t pc, BenderFunction *callee,
                                    int native);

/* ---- Native-to-native continuation (v1): call-enter and native return ----
 *
 * The contract is stated in bender.h. Everything below exists to make
 * `bender_native_call_enter` ALL-OR-NOTHING: every refusal returns before the
 * first byte of fiber state changes, so the executor's ordinary exit at the
 * call PC leaves the interpreter to perform the call exactly once. */

static int native_call_enter_impl(BenderFiber *fiber, Bender callee, int32_t argc,
                                  uint32_t *callpc, uint32_t **out_npc, int allow_capture) {
#ifdef BENDER_NATIVE_EXECUTORS
    /* Runtime off-switch first: one load, and it makes the whole feature
     * disappear without rebuilding. */
    if (!bender_vm.native_continuation) goto refuse;
    /* The debugger bypasses executors entirely (see the resume entry);
     * a chained frame must not be able to step around a breakpoint. */
    if (fiber->flags & BENDER_FIBER_BREAKPOINT) goto refuse;
    /* Callee identity: keywords resolve through resolve_method, cfunctions
     * and non-functions take their own JOP_CALL branches. */
    if (!bender_checktype(callee, BENDER_FUNCTION)) goto refuse;
    {
        BenderFunction *callee_func = bender_unwrap_function(callee);
        BenderFuncDef *def = callee_func->def;
        /* Trace hooks must observe every call. Profiling no longer
         * refuses here (P10 Phase C): the call is recorded after the
         * successful push below, keeping auto-PGO evidence exact. */
        if (callee_func->gc.flags & BENDER_FUNCFLAG_TRACE) goto refuse;
        /* No vararg tuple construction, no environment capture, no struct or
         * named argument rewriting: funcframe's remaining work is then a
         * capacity check, a nil fill and the frame header. */
        if (def->flags & (BENDER_FUNCDEF_FLAG_VARARG |
                          BENDER_FUNCDEF_FLAG_NEEDSENV |
                          BENDER_FUNCDEF_FLAG_STRUCTARG |
                          BENDER_FUNCDEF_FLAG_NAMEDARGS)) goto refuse;
        /* AI-authored: light and read-only frames check live loads. Captured numeric
         * entries borrow the actual installed closure after the GC seam and
         * stop at PC zero if its storage cannot be safely borrowed. */
        if (!allow_capture && def->environments_length != 0 &&
                !(NULL != def->native_code && (def->native_code->frame_contract &
                  (BENDER_NATIVE_LIGHT_FRAME | BENDER_NATIVE_CAPTURED_NUMERIC | BENDER_NATIVE_CAPTURE_READ)))) goto refuse;
        /* funcframe's arity gate, pre-checked so it cannot fail after we
         * commit. `&opt` parameters give min_arity < max_arity with no
         * VARARG flag and omitted optionals are nil-filled by funcframe,
         * exactly as JOP_CALL does -- so this must NOT demand fixed arity. */
        if (argc < def->min_arity || argc > def->max_arity) goto refuse;
        /* The callee must have a descriptor that is enterable at PC 0 and
         * proven for the current validation epoch. bender_native_revalidate
         * stays the sole authority; the cache only skips re-proving while
         * nothing can have changed. */
        if (NULL == def->native_code) goto refuse;
        if (!bender_native_region_allowed(def->native_code, 0)) goto refuse;
        if ((def->native_verified != def->native_code ||
                def->native_verified_epoch != bender_vm.native_epoch) &&
                !bender_native_revalidate(def)) goto refuse;
        /* Depth, exactly as JOP_CALL checks it (vm_maybe_overflow and the
         * maxstack throw). Both are VM-owned error paths: refuse and let the
         * interpreter raise them in its own place. */
        if (fiber->stack_overflowed) goto refuse;
        if (fiber->stacktop > fiber->maxstack) goto refuse;
        /* Everything is proven. From here the edge is ours, so poll exactly
         * once -- JOP_CALL's own vm_maybe_auto_suspend(1) is the poll this
         * replaces, and it is skipped on this path. Nothing has been
         * mutated yet, so an interrupt leaves the argument stack intact and
         * the VM re-executes the call at its own PC. */
        if (bender_native_poll(1)) return 2;
        /* Commit the caller's PC before the push: bender_native_ret_pop and
         * every stack trace read it from the frame, and a panic inside the
         * callee must report the call site, not a stale PC. */
        bender_stack_frame(fiber->data + fiber->frame)->pc = callpc;
        /* P10 Phase C: capture caller identity for call-edge attribution
         * before the push replaces the frame. */
        BenderFunction *caller_func =
            bender_stack_frame(fiber->data + fiber->frame)->func;
        int32_t caller_pc = (NULL != caller_func)
            ? (int32_t) (callpc - caller_func->def->bytecode) : -1;
        if (bender_fiber_funcframe(fiber, callee_func)) {
            /* Unreachable: the arity gate above is funcframe's own test and
             * funcframe checks arity before mutating any state. Treat it as
             * a refusal anyway rather than trusting the comment. */
            goto refuse;
        }
        bender_vm.native_continuations++;
        *out_npc = def->bytecode;
        /* JOP_CALL's vm_checkgc_next(). Without it a long native chain is an
         * unbounded nursery-growth window. */
        BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 1, 0);
        maybe_collect();
        BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 1, 1);
        /* P10 Phase C: record after successful push + collection. All
         * pointers re-derived from frame headers after the collection:
         * C locals (callee_func/caller_func) may dangle if the GC moved
         * heap objects during maybe_collect. Refused routes above fall
         * back to the VM, which records itself. */
        if (NULL != bender_vm.profile_table) {
            BenderStackFrame *newframe =
                bender_stack_frame(fiber->data + fiber->frame);
            BenderFunction *callee_now = newframe->func;
            if (NULL != callee_now) {
                bender_profile_call(callee_now, fiber->data + fiber->frame, argc);
                if (caller_pc >= 0 &&
                        (uintptr_t) newframe->prevframe >= BENDER_FRAME_SIZE) {
                    BenderStackFrame *cframe2 = (BenderStackFrame *)
                        (fiber->data + newframe->prevframe - BENDER_FRAME_SIZE);
                    if (NULL != cframe2->func)
                        bender_profile_calledge(cframe2->func, caller_pc, callee_now, 1);
                }
            }
        }
        return 1;
    }
refuse:
    bender_vm.native_continuation_refusals++;
    return 0;
#else
    (void) fiber;
    (void) callee;
    (void) argc;
    (void) callpc;
    (void) out_npc;
    (void) allow_capture;
    return 0;
#endif
}

BENDER_API int bender_native_call_enter(BenderFiber *fiber, Bender callee, int32_t argc,
                                      uint32_t *callpc, uint32_t **out_npc) {
    if (bender_checktype(callee,BENDER_FUNCTION) &&
            bender_unwrap_function(callee)->def->environments_length != 0 &&
            !(NULL != bender_unwrap_function(callee)->def->native_code &&
              (bender_unwrap_function(callee)->def->native_code->frame_contract &
               (BENDER_NATIVE_LIGHT_FRAME | BENDER_NATIVE_CAPTURED_NUMERIC | BENDER_NATIVE_CAPTURE_READ)))) {
        bender_vm.native_continuation_refusals++;
        return 0;
    }
    return native_call_enter_impl(fiber,callee,argc,callpc,out_npc,0);
}

/* Internal reviewed route; actual closure frame is installed by funcframe
 * before the shared collection seam. Legacy public entry never enables it. */
int bender_native_captured_call_enter(BenderFiber *fiber, Bender callee, int32_t argc,
                                      uint32_t *callpc, uint32_t **out_npc) {
    if (!bender_vm.native_main_region) return 0;
    return native_call_enter_impl(fiber,callee,argc,callpc,out_npc,1);
}

#ifdef BENDER_NATIVE_EXECUTORS
/* Bound on frames chained inside one trampoline entry. A native recursion
 * must not be able to monopolize the quantum or build an unbounded chain
 * between interpreter dispatches; on exhaustion we simply return at the
 * current unexecuted PC in a real frame, which run_vm already accepts. */
#ifndef BENDER_NATIVE_CHAIN_BUDGET
#define BENDER_NATIVE_CHAIN_BUDGET 64
#endif

/* The loop referenced by vm_native_body(). Preconditions, established by the
 * caller: `d` is the current frame's definition, it has a descriptor, the
 * descriptor allows entry at *pc, and the structural verdict is proven for
 * the current epoch. It holds NO state across an executor call that a
 * longjmp would have to unwind (no gcroot, no lock, no counter needing a
 * decrement), so a panic inside a chained callee unwinds through this one C
 * frame as an ordinary two-frame Bender chain. */
BENDER_HOT static BenderNativeStep native_trampoline_loop(BenderFiber *f, BenderFuncDef *d, uint32_t **pc);
/* AI-authored (Phase 3h step 6): direct call edges (native_call_edge.c)
 * nest executor C frames; their depth counts per trampoline invocation. */
BENDER_HOT static BenderNativeStep bender_native_trampoline(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    int saved = bender_vm.native_edge_depth;
    BenderNativeStep step;
    bender_vm.native_edge_depth = 0;
    step = native_trampoline_loop(f, d, pc);
    bender_vm.native_edge_depth = saved;
    return step;
}

BENDER_HOT static BenderNativeStep native_trampoline_loop(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
#ifdef BENDER_NATIVE_FIB_FRAME_SUPPORTED
    if (d->native_code == &bender_native_fib_frame_code)
        return bender_native_fib_frame_execute(f, d, pc);
#endif
    int budget = BENDER_NATIVE_CHAIN_BUDGET;
    BenderNativePrivateContext private_ctx;
    int private_active = bender_native_private_enabled();
    if (private_active) bender_native_private_context_init(&private_ctx);
    for (;;) {
        BenderNativeStep step;
        if (!private_active || !bender_native_private_dispatch(f, d, pc, &private_ctx, &step))
            step = d->native_code->execute(f, d, pc);
        if (step == BENDER_NATIVE_INTERRUPT) return step;
        if (step == BENDER_NATIVE_FRAME) {
            /* Chain DOWN: bender_native_call_enter already pushed the callee
             * frame and did JOP_CALL's GC check. */
        } else {
            /* Chain UP: the executor stopped at an unexecuted ret/retn.
             * ret_pop refuses (touching nothing) for anything the VM must
             * own, in which case this is an ordinary boundary exit. */
            if (!bender_native_ret_pop_deferred(f, pc)) return BENDER_NATIVE_VM;
            /* Keep the committed CALL visible to the collector, matching
             * JOP_RETURN; only the local resume pointer is CALL+1 here. */
            BENDER_NATIVE_RETURN_GC_HOOK(f, 1, 0);
            maybe_collect();
            BENDER_NATIVE_RETURN_GC_HOOK(f, 1, 1);
            /* Reacquire after collection; retain prior native post-GC state. */
            if (!bender_native_defers_pc(f)) bender_fiber_frame(f)->pc = *pc;
        }
        if (--budget <= 0) {
            bender_native_reason_tick(BENDER_NATIVE_REASON_BUDGET);
            BENDER_NATIVE_PRIVATE_BUDGET_HOOK(f, *pc, BENDER_NATIVE_CHAIN_BUDGET);
            return BENDER_NATIVE_VM;
        }
        /* Re-gate for the new current frame. The verdict cache makes this
         * two comparisons unless the epoch moved -- and if a collection or
         * finalizer moved it, re-proving is exactly what must happen. */
        d = bender_stack_frame(f->data + f->frame)->func->def;
        if (NULL == d->native_code) return BENDER_NATIVE_VM;
        if (!bender_native_region_allowed(d->native_code, (uint32_t)(*pc - d->bytecode)))
            return BENDER_NATIVE_VM;
        if ((d->native_verified != d->native_code ||
                d->native_verified_epoch != bender_vm.native_epoch) &&
                !bender_native_revalidate(d)) return BENDER_NATIVE_VM;
    }
}
#endif

#ifdef BENDER_NO_INTERPRETER_INTERRUPT
#define vm_maybe_auto_suspend(COND)
#else
#define vm_maybe_auto_suspend(COND) do { \
    if (vm_poll_condition(COND)) { \
        vm_qrefill_or_suspend(); \
    } \
} while (0)
#endif

/* Phase D3: catchable stack overflow. The fault handler arms
 * fiber->stack_overflowed and commits emergency space; the error
 * surfaces here, never in the handler. Check-and-clear, then panic
 * like any runtime error. Only call paths check: C depth grows solely
 * through nesting (a parked loop cannot deepen the C stack). One
 * predictable branch per call. */
#define vm_maybe_overflow() do { \
    if (fiber->stack_overflowed) { \
        fiber->stack_overflowed = 0; \
        bender_panic("fiber native stack overflow"); \
    } \
} while (0)

/* Templates for certain patterns in opcodes */
#define vm_binop_immediate(op)\
    {\
        Bender op1 = stack[B];\
        if (BENDER_UNLIKELY(!bender_checktype(op1, BENDER_NUMBER))) {\
            vm_commit();\
            Bender _argv[2] = { op1, bender_wrap_number(CS) };\
            Bender a = bender_mcall(#op, 2, _argv);\
            stack = fiber->data + fiber->frame;\
            stack[A] = a;\
            vm_checkgc_pcnext();\
        } else {\
            double x1 = bender_unwrap_number(op1);\
            stack[A] = bender_wrap_number(x1 op CS);\
            vm_pcnext();\
        }\
    }
#define _vm_bitop_immediate(op, mcall, type1, rangecheck, msg, calc)\
    {\
        Bender op1 = stack[B];\
        if (BENDER_UNLIKELY(!bender_checktype(op1, BENDER_NUMBER))) {\
            vm_commit();\
            Bender _argv[2] = { op1, bender_wrap_number(CS) };\
            Bender a = mcall(#op, 2, _argv);\
            stack = fiber->data + fiber->frame;\
            stack[A] = a;\
            vm_checkgc_pcnext();\
        } else {\
            double y1 = bender_unwrap_number(op1);\
            if (!rangecheck(y1)) { vm_commit(); bender_panicf("value %v out of range for " msg, op1); }\
            type1 x1 = (type1) y1;\
            stack[A] = bender_wrap_number((calc));\
            vm_pcnext();\
        }\
    }
/* Unsigned-immediate bitop (JINT_SSU). Identical to
 * _vm_bitop_immediate except the immediate is read via CU (0..255)
 * instead of the sign-extended CS, so masks above 127 work. The
 * non-number path still goes through bender_mcall with the same wrapped
 * immediate, so a non-numeric operand behaves exactly as the register
 * form does. */
#define _vm_bitop_uimmediate(op, type1, rangecheck, msg)\
    {\
        Bender op1 = stack[B];\
        if (BENDER_UNLIKELY(!bender_checktype(op1, BENDER_NUMBER))) {\
            vm_commit();\
            Bender _argv[2] = { op1, bender_wrap_number(CU) };\
            Bender a = bender_mcall(#op, 2, _argv);\
            stack = fiber->data + fiber->frame;\
            stack[A] = a;\
            vm_checkgc_pcnext();\
        } else {\
            double y1 = bender_unwrap_number(op1);\
            if (!rangecheck(y1)) { vm_commit(); bender_panicf("value %v out of range for " msg, op1); }\
            type1 x1 = (type1) y1;\
            stack[A] = bender_wrap_number((type1) (x1 op (type1) CU));\
            vm_pcnext();\
        }\
    }
#define vm_bitop_uimmediate(op) _vm_bitop_uimmediate(op, int32_t, bender_checkintrange, "32-bit signed integers");
#define vm_bitop_immediate(op) _vm_bitop_immediate(op, bender_mcall, int32_t, bender_checkintrange, "32-bit signed integers", (int32_t)(x1 op CS));
#define vm_bitopu_immediate(op) _vm_bitop_immediate(op, bender_mcall, uint32_t, bender_checkuintrange, "32-bit unsigned integers", (uint32_t)(x1 op CS));
#define _vm_binop(op, calc)\
    {\
        Bender op1 = stack[B];\
        Bender op2 = stack[C];\
        if (BENDER_LIKELY(bender_checktype(op1, BENDER_NUMBER) && bender_checktype(op2, BENDER_NUMBER))) {\
            double x1 = bender_unwrap_number(op1);\
            double x2 = bender_unwrap_number(op2);\
            stack[A] = bender_wrap_number(calc);\
            vm_pcnext();\
        } else {\
            vm_commit();\
            Bender a = bender_binop_call(#op, "r" #op, op1, op2);\
            stack = fiber->data + fiber->frame;\
            stack[A] = a;\
            vm_checkgc_pcnext();\
        }\
    }
#define vm_binop(op) _vm_binop(op, x1 op x2)
/* + and * keep x1 as the first source operand (fp_order.h). */
#define vm_binop_add() _vm_binop(+, BENDER_FP_ADD(x1, x2))
#define vm_binop_mul() _vm_binop(*, BENDER_FP_MUL(x1, x2))
#define _vm_bitop(op, call, type1, rangecheck, msg, calc)\
    {\
        Bender op1 = stack[B];\
        Bender op2 = stack[C];\
        if (BENDER_LIKELY(bender_checktype(op1, BENDER_NUMBER) && bender_checktype(op2, BENDER_NUMBER))) {\
            double y1 = bender_unwrap_number(op1);\
            double y2 = bender_unwrap_number(op2);\
            if (!rangecheck(y1)) { vm_commit(); bender_panicf("value %v out of range for " msg, op1); }\
            if (!bender_checkintrange(y2)) { vm_commit(); bender_panicf("rhs must be valid 32-bit signed integer, got %v", op2); }\
            type1 x1 = (type1) y1;\
            int32_t x2 = (int32_t) y2;\
            stack[A] = bender_wrap_number((calc));\
            vm_pcnext();\
        } else {\
            vm_commit();\
            Bender a = call(#op, "r" #op, op1, op2);\
            stack = fiber->data + fiber->frame;\
            stack[A] = a;\
            vm_checkgc_pcnext();\
        }\
    }
#define vm_bitop(op) _vm_bitop(op, bender_binop_call, int32_t, bender_checkintrange, "32-bit signed integers", (int32_t)(x1 op x2))
#define vm_bitopu(op) _vm_bitop(op, bender_binop_call, uint32_t, bender_checkuintrange, "32-bit unsigned integers", (uint32_t)(x1 op x2))
#define vm_compop(op) \
    {\
        Bender op1 = stack[B];\
        Bender op2 = stack[C];\
        if (BENDER_LIKELY(bender_checktype(op1, BENDER_NUMBER) && bender_checktype(op2, BENDER_NUMBER))) {\
            double x1 = bender_unwrap_number(op1);\
            double x2 = bender_unwrap_number(op2);\
            stack[A] = bender_wrap_boolean(x1 op x2);\
            vm_pcnext();\
        } else {\
            vm_commit();\
            Bender a = bender_wrap_boolean(bender_compare(op1, op2) op 0);\
            stack = fiber->data + fiber->frame;\
            stack[A] = a;\
            vm_checkgc_pcnext();\
        }\
    }
#define vm_compop_imm(op) \
    {\
        Bender op1 = stack[B];\
        if (bender_checktype(op1, BENDER_NUMBER)) {\
            double x1 = bender_unwrap_number(op1);\
            double x2 = (double) CS; \
            stack[A] = bender_wrap_boolean(x1 op x2);\
            vm_pcnext();\
        } else {\
            vm_commit();\
            Bender a = bender_wrap_boolean(bender_compare(op1, bender_wrap_integer(CS)) op 0);\
            stack = fiber->data + fiber->frame;\
            stack[A] = a;\
            vm_checkgc_pcnext();\
        }\
    }

/* Trace a function call.
 * This is a macro to avoid stale argv if bender_eprintf resizes the stack
 */
#define vm_do_trace(func, argc, argv) do { \
    BenderFunction* _func = (func);\
    if (_func->def->name) {\
        bender_eprintf("trace (%S", _func->def->name);\
    } else {\
        bender_eprintf("trace (%p", bender_wrap_function(_func));\
    }\
    int32_t _argc = (argc);\
    for (int32_t i = 0; i < _argc; i++) {\
        bender_eprintf(" %p", (argv)[i]);\
    }\
    bender_eprintf(")\n");\
} while (0)

/* Invoke a method once we have looked it up */
static Bender bender_method_invoke(Bender method, int32_t argc, Bender *argv) {
    switch (bender_type(method)) {
        case BENDER_CFUNCTION:
            return (bender_unwrap_cfunction(method))(argc, argv);
        case BENDER_FUNCTION: {
            BenderFunction *fun = bender_unwrap_function(method);
            return bender_call(fun, argc, argv);
        }
        case BENDER_ABSTRACT: {
            BenderAbstract abst = bender_unwrap_abstract(method);
            const BenderAbstractType *at = bender_abstract_type(abst);
            if (NULL != at->call) {
                return at->call(abst, argc, argv);
            }
        }
        /* fallthrough */
        case BENDER_STRING:
        case BENDER_BUFFER:
        case BENDER_TABLE:
        case BENDER_STRUCT:
        case BENDER_ARRAY:
        case BENDER_TUPLE: {
            if (argc != 1) {
                bender_panicf("%v called with %d arguments, possibly expected 1", method, argc);
            }
            if (bender_checktype(method, BENDER_ARRAY) && bender_checkint(argv[0])) {
                int32_t index = bender_unwrap_integer(argv[0]);
                BenderArray *array = bender_unwrap_array(method);
                if (index >= 0 && index < array->count) {
                    return array->data[index];
                }
            }
            return bender_in(method, argv[0]);
        }
        default: {
            if (argc != 1) {
                bender_panicf("%v called with %d arguments, possibly expected 1", method, argc);
            }
            return bender_in(argv[0], method);
        }
    }
}

/* Call a non function type from a JOP_CALL or JOP_TAILCALL instruction.
 * Assumes that the arguments are on the fiber stack. */
static Bender call_nonfn(BenderFiber *fiber, Bender callee) {
    int32_t argc = fiber->stacktop - fiber->stackstart;
    fiber->stacktop = fiber->stackstart;
    return bender_method_invoke(callee, argc, fiber->data + fiber->stacktop);
}

/* Method lookup could potentially handle tables specially... */
static Bender method_to_fun(Bender method, Bender obj) {
    return bender_get(obj, method);
}

/* Get a callable from a keyword method name and ensure that it is valid. */
static Bender resolve_method(Bender name, BenderFiber *fiber) {
    int32_t argc = fiber->stacktop - fiber->stackstart;
    if (argc < 1) bender_panicf("method call (%v) takes at least 1 argument, got 0", name);
    Bender callee = method_to_fun(name, fiber->data[fiber->stackstart]);
    if (bender_checktype(callee, BENDER_NIL))
        bender_panicf("unknown method %v invoked on %v", name, fiber->data[fiber->stackstart]);
    return callee;
}

/* Lookup method on value x */
static Bender bender_method_lookup(Bender x, const char *name) {
    return method_to_fun(bender_ckeywordv(name), x);
}

static Bender bender_unary_call(const char *method, Bender arg) {
    Bender m = bender_method_lookup(arg, method);
    if (bender_checktype(m, BENDER_NIL)) {
        bender_panicf("could not find method :%s for %v", method, arg);
    } else {
        Bender argv[1] = { arg };
        return bender_method_invoke(m, 1, argv);
    }
}

/* Call a method first on the righthand side, and then on the left hand side with a prefix */
static Bender bender_binop_call(const char *lmethod, const char *rmethod, Bender lhs, Bender rhs) {
    Bender lm = bender_method_lookup(lhs, lmethod);
    if (bender_checktype(lm, BENDER_NIL)) {
        /* Invert order for rmethod */
        Bender lr = bender_method_lookup(rhs, rmethod);
        Bender argv[2] = { rhs, lhs };
        if (bender_checktype(lr, BENDER_NIL)) {
            bender_panicf("could not find method :%s for %v or :%s for %v",
                         lmethod, lhs,
                         rmethod, rhs);
        }
        return bender_method_invoke(lr, 2, argv);
    } else {
        Bender argv[2] = { lhs, rhs };
        return bender_method_invoke(lm, 2, argv);
    }
}

/* Forward declaration of the full check (errors, messages: out of line). */
static BenderSignal bender_check_can_resume_full(BenderFiber *fiber, Bender *out, int is_cancel);
/* AI-authored: the resume opcodes' check, kept as a small inline test of the
 * all-clear case so it stays inlined into run_vm whatever the inliner's budget
 * (it was a call per resume once the allocator fast path grew); every other
 * case takes the full function, which recomputes and reports. */
static inline BenderSignal bender_check_can_resume(BenderFiber *fiber, Bender *out, int is_cancel) {
    if (BENDER_LIKELY(bender_vm.stackn < BENDER_RECURSION_GUARD &&
            (NULL == bender_vm.fiber || !(fiber->gc.flags & BENDER_FIBER_EV_GCFLAG_ROOT)))) {
        BenderFiberStatus st = bender_fiber_status(fiber);
        if (!(st == BENDER_STATUS_ALIVE || st == BENDER_STATUS_DEAD ||
                (st >= BENDER_STATUS_USER0 && st <= BENDER_STATUS_USER4) ||
                st == BENDER_STATUS_ERROR))
            return BENDER_SIGNAL_OK;
    }
    return bender_check_can_resume_full(fiber, out, is_cancel);
}
/* P3.6: walk the resume chain for shared-stack fibers parked mid-C
 * (child links verified intact — a stale link means that ancestor
 * already unwound normally). Self excluded (the suspender abandons
 * cleanly and re-primes). Bounded. */
static int bender_fiber_chain_has_shared(BenderFiber *fiber);static BenderSignal bender_continue_no_check(BenderFiber *fiber, Bender in, Bender *out);
static void bender_suspend_swap(BenderFiber *fiber, BenderSignal sig, Bender payload);

/* PGO type-profile collector (Phase 1). Records observed param/return
 * types per function while bender_vm.profile_table is non-NULL. Keyed by
 * BenderFuncDef* identity; each entry holds a strong function reference so
 * profiled defs survive. Masks are uint32 bit sets over BenderType (16
 * types fit). Zero cost when off: callers guard on the NULL table. */
#define BENDER_PROFILE_MAXPARAMS 8
#define BENDER_PROFILE_ELEMSAMPLE 8
/* Phase 4B: distinct observed VALUES per scalar atom param slot. A
 * slot observing more distinct values than this is marked open (the
 * consumer must refuse closed-set reasoning for it), never a huge
 * set. */
#define BENDER_PROFILE_VALSAMPLE 8
#define BENDER_PROFILE_SIGSAMPLE 8
/* Stream D step A: distinct observed table/struct KEY SETS per param
 * slot ("shapes"). ttfx-style record passing means most unprovable
 * params are tables carrying a fixed key set -- a struct wearing a
 * hash table's clothing. Recording the observed key sets lets the
 * build emit a real C struct with offset field access instead of
 * bender_table_get hash probes. Same discipline as VALSAMPLE above: a
 * slot observing more distinct shapes than this is marked OPEN and the
 * consumer must keep it a boxed BenderTable* -- exactly the correct
 * outcome for a genuine dictionary (dynamic keys), so real
 * dictionaries disqualify themselves automatically. */
#define BENDER_PROFILE_SHAPESAMPLE 4
/* Guard against pathological records: a key set wider than this is
 * treated as open rather than flattened (struct layout churn stops
 * being worth it, and it signals the value is used as a map). ttfx's
 * widest real record (canvas) is ~18 keys. */
#define BENDER_PROFILE_SHAPEMAXKEYS 24

/* Direct-mapped entry cache (auto-PGO): real programs alternate
 * between functions, so a last-entry cache thrashes (16x slowdown
 * observed on alternating calls); 16 lines keyed by def-pointer hash
 * hold the hot working set instead. Hits cost ~10 ALU ops (no
 * hashing); misses take the full path and refill (flushing the
 * evicted line first). Flush-all runs at every site that swaps or
 * reads the table (stop, reset, rows), so counts are never lost. The
 * non-moving collector keeps cached pointers valid while their table
 * is current, which the pt-identity check enforces. */
#define BENDER_PROFILE_CACHELINES 64
/* Bounded diagnostic branch evidence: no allocation or collection in a jump.
 * AI-authored (S0.5): raised from 256 so that large hot definitions (ttfx
 * ctx-frame-string is 313 instructions, ease 601) get per-PC :edges,
 * :receivers and :calledges. Above this the definition stays explicitly
 * unobserved. The profile readers (tools/callgraph.ben profile-rows,
 * tools/profile-merge.ben) accept vectors up to this many PCs; keep them in
 * step. */
#define BENDER_PROFILE_EDGE_MAXPC 1024
typedef struct {
    BenderTable *pt;
    BenderFuncDef *def;
    BenderTable *e;
    int64_t calls;
    uint32_t rets;
    uint32_t tick;
    int live;
    BenderArray *pa;
    BenderArray *ea;
    BenderArray *mn;
    BenderArray *mx;
    BenderArray *va;
    BenderArray *sh;
    BenderArray *ks;
    Bender sig;
    BenderArray *edges;
    BenderArray *receivers;
    BenderArray *read_lengths;
    BenderArray *pce;
    /* AI-authored (P10 Phase C): param masks accumulated in the cache line
     * (exact every call, OR-flushed to pa on eviction). */
    uint32_t pamask[BENDER_PROFILE_MAXPARAMS];
} BenderProfileCache;
/* Phase C: the fast-path cache is per-thread. Worker VMs share this
 * translation unit across OS threads; a single global would let two
 * workers fill/use it concurrently (params landing in the wrong
 * function's arrays). Thread-local keeps every VM disjoint. Static
 * storage is zero-initialized. */
static BENDER_THREAD_LOCAL BenderProfileCache bender_profile_cache[BENDER_PROFILE_CACHELINES];
/* AI-authored (P10 Phase B): shared event tick for edge/receiver/call-edge
 * sampling. The first 4096 events record exactly (small programs and the
 * PGO suites keep byte-identical evidence); beyond that, 1 in 16 events
 * records and dump scales counts by 16. Consumers of sampled fields are
 * guard-backed shaping decisions (see pgo-cheap-profiling.md). */
static BENDER_THREAD_LOCAL unsigned long long bender_profile_event_tick;
static int bender_profile_event_sampled(void) {
    if (bender_vm.profile_wpo) return 1; /* No scaling of the warm prefix. */
    unsigned long long t = bender_profile_event_tick++;
    return t < 4096 || (t & 15) == 0;
}

static uint32_t bender_profile_line(BenderFuncDef *def) {
    uintptr_t h = (uintptr_t) def;
    h ^= h >> 12;
    return (h >> 4) % BENDER_PROFILE_CACHELINES;
}

static void bender_profile_flush_line(uint32_t ln) {
    BenderProfileCache *c = &bender_profile_cache[ln];
    if (c->live) {
        int32_t i;
        bender_table_put(c->e, bender_ckeywordv("calls"),
                        bender_wrap_integer(c->calls));
        bender_table_put(c->e, bender_ckeywordv("rets"),
                        bender_wrap_integer((int64_t) c->rets));
        if (NULL != c->pa) {
            for (i = 0; i < BENDER_PROFILE_MAXPARAMS && i < c->pa->count; i++) {
                uint32_t m = (uint32_t) bender_unwrap_integer(c->pa->data[i]) |
                             c->pamask[i];
                c->pa->data[i] = bender_wrap_integer((int64_t) m);
            }
        }
        c->live = 0;
    }
}

static void bender_profile_flush(void) {
    uint32_t ln;
    for (ln = 0; ln < BENDER_PROFILE_CACHELINES; ln++)
        bender_profile_flush_line(ln);
}

static void bender_profile_cache_fill(BenderTable *pt, BenderFuncDef *def, BenderTable *e) {
    /* Miss path flushes first (per the collector contract): the live
     * entry's C-side calls/rets would otherwise be lost on eviction. */
    uint32_t ln = bender_profile_line(def);
    BenderProfileCache *c = &bender_profile_cache[ln];
    bender_profile_flush_line(ln);
    c->pt = pt;
    c->def = def;
    c->e = e;
    c->calls =
        bender_unwrap_integer(bender_table_get(e, bender_ckeywordv("calls")));
    c->rets =
        (uint32_t) bender_unwrap_integer(bender_table_get(e, bender_ckeywordv("rets")));
    c->pa = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("params")));
    c->ea = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("elems")));
    c->mn = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("mins")));
    c->mx = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("maxs")));
    c->va = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("vals")));
    c->sh = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("shapes")));
    {
        Bender ks = bender_table_get(e, bender_ckeywordv("keysets"));
        c->ks = bender_checktype(ks, BENDER_ARRAY) ? bender_unwrap_array(ks) : NULL;
    }
    c->sig = bender_table_get(e, bender_ckeywordv("signatures"));
    {
        Bender edge = bender_table_get(e, bender_ckeywordv("edges"));
        c->edges = bender_checktype(edge, BENDER_ARRAY) ? bender_unwrap_array(edge) : NULL;
        edge = bender_table_get(e, bender_ckeywordv("receivers"));
        c->receivers = bender_checktype(edge, BENDER_ARRAY) ? bender_unwrap_array(edge) : NULL;
        c->read_lengths = NULL;
        if (bender_vm.profile_wpo) {
            edge = bender_table_get(e, bender_ckeywordv("wpo-lengths"));
            if (bender_checktype(edge, BENDER_ARRAY)) c->read_lengths = bender_unwrap_array(edge);
        }
        edge = bender_table_get(e, bender_ckeywordv("calledges"));
        c->pce = bender_checktype(edge, BENDER_ARRAY) ? bender_unwrap_array(edge) : NULL;
    }
    /* P10 Phase C: seed mask accumulators from the entry array. */
    memset(c->pamask, 0, sizeof(c->pamask));
    if (NULL != c->pa) {
        int32_t i;
        for (i = 0; i < BENDER_PROFILE_MAXPARAMS && i < c->pa->count; i++)
            c->pamask[i] = (uint32_t) bender_unwrap_integer(c->pa->data[i]);
    }
    c->live = 1;
}

/* A dead def's cache line (BENDER_PROFILE_DEF_FLUSH, default on, read
 * once). bender_profile_hit matches on the def pointer alone, and nothing
 * invalidated a line when its def died, so once the weak :func (below) let
 * a def be freed and its address be reused, the new def's calls hit the old
 * line and were counted into the dead def's entry; the new def never got
 * an entry (test/suite-profile-def-reuse.ben). The sweep now calls this for
 * every freed def: a line naming it is flushed into its own entry and
 * emptied. Must not allocate. */
static int bender_profile_def_flush_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_PROFILE_DEF_FLUSH");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

void bender_profile_def_freed(BenderFuncDef *def) {
    uint32_t ln = bender_profile_line(def);
    BenderProfileCache *c = &bender_profile_cache[ln];
    if (bender_vm.profile_wpo && bender_vm.profile_table && !bender_vm.gc_teardown_inline) {
        /* Keep the old row available for export until the address is
         * reused. A WPO row must never span two definitions, even when
         * their source identities (or their words) happen to coincide. */
        Bender entry = bender_table_get(bender_vm.profile_table, bender_wrap_pointer(def));
        if (bender_checktype(entry, BENDER_TABLE))
            bender_table_put_raw(bender_unwrap_table(entry), bender_ckeywordv("wpo-dead"),
                                 bender_wrap_true());
    }
    if (c->def != def || !c->live || (!bender_vm.profile_wpo && !bender_profile_def_flush_on())) return;
    /* VM teardown frees everything, entries included: just forget the
     * line. So does a line of a table that is no longer the live one. */
    if (bender_vm.gc_teardown_inline || c->pt != bender_vm.profile_table) {
        c->live = 0;
        c->def = NULL;
        return;
    }
    /* Write the counts back now, while the entry is surely alive (the live
     * pt is a root of every collection and holds it; a later miss on a
     * reused address replaces it in pt). Existing keys, integer values: no
     * allocation. */
    bender_profile_flush_line(ln);
    c->def = NULL;
}

static BENDER_THREAD_LOCAL unsigned long long bender_profile_hits;
static BENDER_THREAD_LOCAL unsigned long long bender_profile_misses;

static BenderProfileCache *bender_profile_hit(BenderFunction *func) {
    BenderProfileCache *c = &bender_profile_cache[bender_profile_line(func->def)];
    if (c->live && c->pt == bender_vm.profile_table && c->def == func->def) {
        bender_profile_hits++;
        return c;
    }
    bender_profile_misses++;
    return NULL;
}

/* Weak :func (BENDER_PROFILE_WEAK_FUNC, default on). An entry used to hold
 * :func, the first closure seen for its def, strongly. The table is a root
 * of every fiber-scoped minor (gc.c), so each actor's minor marked those
 * closures: their envs reach the live stack of the fiber that made them
 * (and through it every parked proc), and their defs reach most of the
 * profiled code. Each minor was O(live fibers + profiled code).
 *
 * Now an entry records its identity as plain data (:id-source, :id-line,
 * :id-name, what bender_profile_rows reports) and keeps the closure only in
 * a weak-valued side table, :funcref {:f func}. The table therefore reaches
 * no function, env, def or stack. A def whose closures all die can be freed
 * and its address reused; bender_profile_entry then finds an entry whose
 * identity differs and starts a fresh one (same identity: the same source
 * location, merged, as rows would merge them anyway).
 *
 * debug/profile-stop runs one full collection (which judges weak entries)
 * and then copies each still-live :funcref back into :func, so the returned
 * table looks as before for every function still alive. */
static int bender_profile_weak_func_on(void) {
    static int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_PROFILE_WEAK_FUNC");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

static Bender bender_profile_id_source(BenderFuncDef *def) {
    return NULL == def->source ? bender_wrap_nil() : bender_wrap_string(def->source);
}

static int64_t bender_profile_id_line(BenderFuncDef *def) {
    return (NULL != def->sourcemap && def->bytecode_length > 0)
        ? (int64_t) def->sourcemap[0].line : -1;
}

static Bender bender_profile_id_name(BenderFuncDef *def) {
    return NULL == def->name ? bender_wrap_nil() : bender_wrap_string(def->name);
}

/* For an existing entry found under func->def's address: 1 if it is this
 * def's entry (refreshing the weak ref), 0 if it belongs to a dead def
 * whose address was reused by a different source location. */
static int bender_profile_entry_matches(BenderTable *e, BenderFunction *func) {
    Bender ref = bender_table_get(e, bender_ckeywordv("funcref"));
    BenderTable *rt;
    Bender f;
    if (!bender_checktype(ref, BENDER_TABLE)) return 1;
    rt = bender_unwrap_table(ref);
    f = bender_table_get(rt, bender_ckeywordv("f"));
    if (bender_checktype(f, BENDER_FUNCTION) && bender_unwrap_function(f) == func) return 1;
    if (!bender_equals(bender_table_get(e, bender_ckeywordv("id-source")),
                       bender_profile_id_source(func->def)) ||
            bender_unwrap_integer(bender_table_get(e, bender_ckeywordv("id-line"))) !=
                bender_profile_id_line(func->def) ||
            !bender_equals(bender_table_get(e, bender_ckeywordv("id-name")),
                           bender_profile_id_name(func->def)) ||
            /* AI-authored (bytecode increment 1): never merge per-PC
             * evidence of two codegen generations into one entry. */
            bender_unwrap_integer(bender_table_get(e, bender_ckeywordv("codegen"))) !=
                (int32_t)(((uint32_t) func->def->flags & BENDER_FUNCDEF_FLAG_CODEGEN_MASK) >>
                          BENDER_FUNCDEF_FLAG_CODEGEN_SHIFT)) {
        return 0;
    }
    bender_table_put_raw(rt, bender_ckeywordv("f"), bender_wrap_function(func));
    return 1;
}

static BenderTable *bender_profile_lookup(BenderFunction *func) {
    Bender value = bender_table_get(bender_vm.profile_table, bender_wrap_pointer(func->def));
    if (!bender_checktype(value, BENDER_TABLE)) return NULL;
    BenderTable *entry = bender_unwrap_table(value);
    if (bender_vm.profile_wpo &&
            bender_truthy(bender_table_get(entry, bender_ckeywordv("wpo-dead"))))
        return NULL;
    return entry;
}

static BenderTable *bender_profile_entry(BenderFunction *func) {
    BenderTable *pt = bender_vm.profile_table;
    Bender key = bender_wrap_pointer(func->def);
    BenderTable *existing = bender_profile_lookup(func);
    if (NULL != existing && bender_profile_weak_func_on() &&
            !bender_profile_entry_matches(existing, func)) {
        /* A dead def's entry at a reused address: start this def's own. */
        existing = NULL;
    }
    if (NULL == existing) {
        int i;
        BenderTable *e = bender_table(4);
        BenderArray *pa;
        Bender eroot;
        /* Root until inserted: table_put can trigger a collection that
         * would otherwise sweep the still-floating entry. */
        eroot = bender_wrap_table(e);
        bender_gcroot(eroot);
        pa = bender_array(BENDER_PROFILE_MAXPARAMS);
        bender_gcroot(bender_wrap_array(pa));
        /* P3.4 bookkeeping puts: the profiler's entry table is
         * observation bookkeeping, not value-graph ownership — the
         * same class as pt itself (marshal memo, threaded registry).
         * The "func" put especially crosses heaps by design: profiling
         * a call made by a NON-strict fiber (e.g. protect's fresh
         * fiber inside a strict proc) stores a child-heap (isolated)
         * function into a caller-heap entry table; the plain put's
         * barrier panicked there, killing strict procs in AOT
         * binaries (auto-PGO instruments every call). put_raw keeps
         * generational-dirty marking and skips the export panic. */
        if (bender_profile_weak_func_on()) {
            BenderTable *rt = bender_table_weakv(1);
            bender_table_put_raw(rt, bender_ckeywordv("f"), bender_wrap_function(func));
            bender_table_put_raw(e, bender_ckeywordv("funcref"), bender_wrap_table(rt));
            bender_table_put_raw(e, bender_ckeywordv("id-source"), bender_profile_id_source(func->def));
            bender_table_put_raw(e, bender_ckeywordv("id-line"),
                                 bender_wrap_integer(bender_profile_id_line(func->def)));
            bender_table_put_raw(e, bender_ckeywordv("id-name"), bender_profile_id_name(func->def));
        } else {
            bender_table_put_raw(e, bender_ckeywordv("func"), bender_wrap_function(func));
        }
        /* AI-authored (bytecode increment 1): the codegen generation of the
         * profiled definition, recorded at creation like the weak id-*
         * fields. Per-PC evidence (:edges/:receivers/:calledges) is only
         * meaningful for bytecode of the same generation. */
        bender_table_put_raw(e, bender_ckeywordv("codegen"),
                             bender_wrap_integer((int32_t)(((uint32_t) func->def->flags &
                                     BENDER_FUNCDEF_FLAG_CODEGEN_MASK) >>
                                     BENDER_FUNCDEF_FLAG_CODEGEN_SHIFT)));
        bender_table_put_raw(e, bender_ckeywordv("calls"), bender_wrap_integer(0));
        /* The GC sweep must be able to update an existing key without
         * allocating, even for a definition too large to export. */
        if (bender_vm.profile_wpo)
            bender_table_put_raw(e, bender_ckeywordv("wpo-dead"), bender_wrap_false());
        for (i = 0; i < BENDER_PROFILE_MAXPARAMS; i++)
            bender_array_push(pa, bender_wrap_integer(0));
        bender_table_put_raw(e, bender_ckeywordv("params"), bender_wrap_array(pa));
        {
            /* Parallel element-type masks: for array params, the OR of
             * the first elements' types (heuristic sample, see call
             * path). Zero for non-arrays. Evidence for SoA-kernel
             * shaping, not proof. */
            BenderArray *ea = bender_array(BENDER_PROFILE_ELEMSAMPLE);
            bender_gcroot(bender_wrap_array(ea));
            for (i = 0; i < BENDER_PROFILE_ELEMSAMPLE; i++)
                bender_array_push(ea, bender_wrap_integer(0));
            bender_table_put_raw(e, bender_ckeywordv("elems"), bender_wrap_array(ea));
            bender_gcunroot(bender_wrap_array(ea));
        }
        {
            /* Parallel min/max for number params (PGO range evidence:
             * unanimous min >= 0 seeds nonneg int-division shaping).
             * +inf/-inf sentinels mean unobserved (dumped as nil). */
            BenderArray *mn = bender_array(BENDER_PROFILE_MAXPARAMS);
            BenderArray *mx = bender_array(BENDER_PROFILE_MAXPARAMS);
            bender_gcroot(bender_wrap_array(mn));
            bender_gcroot(bender_wrap_array(mx));
            for (i = 0; i < BENDER_PROFILE_MAXPARAMS; i++) {
                bender_array_push(mn, bender_wrap_number(INFINITY));
                bender_array_push(mx, bender_wrap_number(-INFINITY));
            }
            bender_table_put_raw(e, bender_ckeywordv("mins"), bender_wrap_array(mn));
            bender_table_put_raw(e, bender_ckeywordv("maxs"), bender_wrap_array(mx));
            bender_gcunroot(bender_wrap_array(mn));
            bender_gcunroot(bender_wrap_array(mx));
        }
        {
            /* Phase 4B: closed-value-set evidence for scalar atom
             * (string/keyword/symbol) param slots. Per slot: nil =
             * unobserved, array = observed distinct values (bounded by
             * BENDER_PROFILE_VALSAMPLE), true = open (too many distinct
             * values observed -- closed-set reasoning must refuse).
             * Booleans can never be a recorded atom value, so `true`
             * is an unambiguous marker. Values stay alive through the
             * entry table exactly like the mask arrays. */
            BenderArray *va = bender_array(BENDER_PROFILE_MAXPARAMS);
            bender_gcroot(bender_wrap_array(va));
            for (i = 0; i < BENDER_PROFILE_MAXPARAMS; i++)
                bender_array_push(va, bender_wrap_nil());
            bender_table_put_raw(e, bender_ckeywordv("vals"), bender_wrap_array(va));
            bender_gcunroot(bender_wrap_array(va));
        }
        {
            /* Stream D step A: observed table/struct KEY SETS per slot.
             * Per slot: nil = unobserved, array of key-arrays = the
             * distinct observed shapes (bounded by
             * BENDER_PROFILE_SHAPESAMPLE), true = open (too many
             * distinct shapes, or a key set wider than
             * BENDER_PROFILE_SHAPEMAXKEYS, or a non-keyword key --
             * consumers must keep the slot a boxed table). Booleans can
             * never be a recorded shape, so `true` is unambiguous, the
             * same marker discipline as :vals above. */
            BenderArray *sh = bender_array(BENDER_PROFILE_MAXPARAMS);
            bender_gcroot(bender_wrap_array(sh));
            for (i = 0; i < BENDER_PROFILE_MAXPARAMS; i++)
                bender_array_push(sh, bender_wrap_nil());
            bender_table_put_raw(e, bender_ckeywordv("shapes"), bender_wrap_array(sh));
            bender_gcunroot(bender_wrap_array(sh));
        }
        {
            /* AI-authored (S0.5): per-slot key-set SUMMARY that survives
             * nil-valued keys. A record whose optional fields are removed
             * when set to nil (bender_table_put with a nil value deletes
             * the key) shows a different key set per call and opens
             * :shapes after BENDER_PROFILE_SHAPESAMPLE distinct sets, even
             * though its field vocabulary is closed. Per slot: nil =
             * unobserved, true = open (a non-keyword key, or a key union
             * wider than BENDER_PROFILE_SHAPEMAXKEYS), otherwise a
             * 2-element array [required union]: the intersection and the
             * union of the observed keyword key sets. Advisory shaping
             * evidence only (sampled like :shapes); a consumer must still
             * guard every key's presence at run time. */
            BenderArray *ks = bender_array(BENDER_PROFILE_MAXPARAMS);
            bender_gcroot(bender_wrap_array(ks));
            for (i = 0; i < BENDER_PROFILE_MAXPARAMS; i++)
                bender_array_push(ks, bender_wrap_nil());
            bender_table_put_raw(e, bender_ckeywordv("keysets"), bender_wrap_array(ks));
            bender_gcunroot(bender_wrap_array(ks));
        }
        bender_table_put_raw(e, bender_ckeywordv("rets"), bender_wrap_integer(0));
        /* Allocate once per profiled definition, never at a branch or poll.
         * Large definitions remain explicitly unobserved rather than having
         * their PCs aliased to unrelated sites. */
        if (func->def->bytecode_length <= BENDER_PROFILE_EDGE_MAXPC) {
            if (bender_vm.profile_wpo) bender_profile_wpo_snapshot(e, func->def);
            BenderArray *edges = bender_array(func->def->bytecode_length * 2);
            bender_gcroot(bender_wrap_array(edges));
            for (i = 0; i < func->def->bytecode_length * 2; i++)
                bender_array_push(edges, bender_wrap_integer(0));
            bender_table_put_raw(e, bender_ckeywordv("edges"), bender_wrap_array(edges));
            bender_gcunroot(bender_wrap_array(edges));
            /* One type-mask slot per original bytecode PC. This does not
             * infer a shape or authorize a specialization on its own. */
            BenderArray *receivers = bender_array(func->def->bytecode_length);
            bender_gcroot(bender_wrap_array(receivers));
            for (i = 0; i < func->def->bytecode_length; i++)
                bender_array_push(receivers, bender_wrap_integer(0));
            bender_table_put_raw(e, bender_ckeywordv("receivers"), bender_wrap_array(receivers));
            bender_gcunroot(bender_wrap_array(receivers));
            /* One call-edge attribution slot per original bytecode PC:
             * nil = unobserved, [calleeName total native] = exactly one
             * callee NAME observed at this PC, true = open (a second
             * distinct callee, or an unnamed one). Same discipline as
             * :elems above -- this is a per-PC heuristic sample that
             * decides WHERE a guard is emitted, never what a guard may
             * skip. It is NOT a type or identity proof: a name is not a
             * FuncDef, and the slot can be rebound between the profiled
             * run and the build. Consumers must still verify the callee
             * at run time (bender_native_call_enter does). */
            BenderArray *calledges = bender_array(func->def->bytecode_length);
            bender_gcroot(bender_wrap_array(calledges));
            for (i = 0; i < func->def->bytecode_length; i++)
                bender_array_push(calledges, bender_wrap_nil());
            bender_table_put_raw(e, bender_ckeywordv("calledges"), bender_wrap_array(calledges));
            bender_gcunroot(bender_wrap_array(calledges));
        }
        /* Joint, full-arity tag vectors; true denotes OPEN. The entry
         * owns this array and every nested vector across GC. */
        {
            BenderArray *hist = bender_array(0);
            bender_gcroot(bender_wrap_array(hist));
            bender_table_put_raw(e, bender_ckeywordv("signatures"), bender_wrap_array(hist));
            bender_gcunroot(bender_wrap_array(hist));
        }
        /* P3.4 bookkeeping put: pt is the profiler's identity map
         * (function-pointer keyed), the same class as the marshal
         * memo and threaded registry. Under strict procs the plain
         * put panicked (a child-allocated entry is isolated, pt is
         * VM-global shared) — killing every strict proc in AOT
         * binaries, which auto-PGO instruments. put_raw keeps
         * generational-dirty marking (minors stay sound) and skips
         * the barrier/export panic. */
        bender_table_put_raw(pt, key, bender_wrap_table(e));
        bender_gcunroot(bender_wrap_array(pa));
        bender_gcunroot(eroot);
        bender_profile_cache_fill(pt, func->def, e);
        return e;
    }
    bender_profile_cache_fill(pt, func->def, existing);
    return existing;
}

static void bender_profile_call(BenderFunction *func, const Bender *argv, int32_t argc) {
    int32_t n, i;
    BenderArray *pa, *ea, *mn, *mx, *va, *sh, *ks;
    BenderProfileCache *hit = bender_profile_hit(func);
    if (NULL != hit) {
        pa = hit->pa;
        ea = hit->ea;
        mn = hit->mn;
        mx = hit->mx;
        va = hit->va;
        sh = hit->sh;
        ks = hit->ks;
        hit->calls++;
    } else {
        BenderTable *e = bender_profile_entry(func);
        (void) e;
        hit = bender_profile_hit(func);
        pa = hit->pa;
        ea = hit->ea;
        mn = hit->mn;
        mx = hit->mx;
        va = hit->va;
        sh = hit->sh;
        ks = hit->ks;
        hit->calls++;
    }
    n = argc < BENDER_PROFILE_MAXPARAMS ? argc : BENDER_PROFILE_MAXPARAMS;
    if (!bender_checktype(hit->sig, BENDER_BOOLEAN)) {
        if (argc < 0 || argc > BENDER_PROFILE_MAXPARAMS) {
            hit->sig = bender_wrap_true();
            bender_table_put_raw(hit->e, bender_ckeywordv("signatures"), hit->sig);
        } else {
            BenderArray *hist = bender_unwrap_array(hit->sig);
            int32_t k, found = 0;
            for (k = 0; k < hist->count; k++) {
                BenderArray *entry = bender_unwrap_array(hist->data[k]);
                BenderArray *tags = bender_unwrap_array(entry->data[0]);
                int32_t j;
                if (tags->count != argc) continue;
                for (j = 0; j < argc; j++)
                    if ((uint32_t) bender_unwrap_integer(tags->data[j]) !=
                        (uint32_t) bender_type(argv[j])) break;
                if (j == argc) {
                    entry->data[1] = bender_wrap_integer(bender_unwrap_integer(entry->data[1]) + 1);
                    found = 1;
                    break;
                }
            }
            if (!found) {
                if (hist->count >= BENDER_PROFILE_SIGSAMPLE) {
                    hit->sig = bender_wrap_true();
                    bender_table_put_raw(hit->e, bender_ckeywordv("signatures"), hit->sig);
                } else {
                    BenderArray *entry = bender_array(2);
                    BenderArray *tags;
                    bender_gcroot(bender_wrap_array(entry));
                    tags = bender_array(argc);
                    bender_gcroot(bender_wrap_array(tags));
                    for (k = 0; k < argc; k++)
                        bender_array_push(tags, bender_wrap_integer(bender_type(argv[k])));
                    bender_array_push(entry, bender_wrap_array(tags));
                    bender_array_push(entry, bender_wrap_integer(1));
                    bender_array_push(hist, bender_wrap_array(entry));
                    bender_gcunroot(bender_wrap_array(tags));
                    bender_gcunroot(bender_wrap_array(entry));
                }
            }
        }
    }
    /* Sample the expensive parts: type masks and call counts stay exact
     * every call (seeding unanimity must be exact). */
    ++hit->tick;
    /* P10: widen the full-evidence sampling interval 1-in-8 -> 1-in-64.
     * Per-field consumers (see docs/internals/pgo-cheap-profiling.md):
     * :mins seeds nonnegativity (guarded fail-loud downstream), :vals
     * feeds inline dispatchers (0 = fallback), :elems/:maxs/:shapes/
     * :keysets are diagnostic/merge-only today. Sampling only narrows
     * evidence (false-closed/false-nonneg risk costs deopts, never
     * wrong code); suites check seeds on small programs. Calls 1-63
     * per cache line are guaranteed full (calls++ precedes the test). */
    int full = (hit->calls < 64) || ((hit->tick & 63) == 0);
    for (i = 0; i < n; i++) {
        /* One type computation per arg (checktype would recompute).
         * P10 Phase C: masks accumulate in the cache line, not pa. */
        uint32_t at = (uint32_t) bender_type(argv[i]);
        hit->pamask[i] |= (1u << at);
        if (full && at == (uint32_t) BENDER_NUMBER) {
            double v = bender_unwrap_number(argv[i]);
            if (v < bender_unwrap_number(mn->data[i])) mn->data[i] = bender_wrap_number(v);
            if (v > bender_unwrap_number(mx->data[i])) mx->data[i] = bender_wrap_number(v);
        }
        if (full && at == (uint32_t) BENDER_ARRAY) {
            BenderArray *av = bender_unwrap_array(argv[i]);
            int32_t k, nk = av->count < BENDER_PROFILE_ELEMSAMPLE ? av->count : BENDER_PROFILE_ELEMSAMPLE;
            uint32_t em = (uint32_t) bender_unwrap_integer(ea->data[i]);
            for (k = 0; k < nk; k++)
                em |= (1u << (uint32_t) bender_type(av->data[k]));
            ea->data[i] = bender_wrap_integer((int64_t) em);
        }
        if (full && (at == (uint32_t) BENDER_STRING ||
                     at == (uint32_t) BENDER_SYMBOL ||
                     at == (uint32_t) BENDER_KEYWORD)) {
            /* Phase 4B: sample the concrete VALUE for scalar atom
             * params (same sampled discipline as the element/min-max
             * evidence above). bender_equals is content
             * equality for strings and pointer equality for interned
             * keywords/symbols -- exactly Bender's own equality. The
             * freshly built vs array is rooted across its pushes and
             * becomes reachable through the entry table on store. */
            Bender slotv = va->data[i];
            if (!bender_checktype(slotv, BENDER_BOOLEAN)) {
                BenderArray *vs = bender_checktype(slotv, BENDER_ARRAY)
                    ? bender_unwrap_array(slotv) : NULL;
                int32_t k, found = 0;
                if (NULL != vs)
                    for (k = 0; k < vs->count; k++)
                        if (bender_equals(vs->data[k], argv[i])) {
                            found = 1;
                            break;
                        }
                if (!found) {
                    if (NULL == vs) {
                        vs = bender_array(BENDER_PROFILE_VALSAMPLE);
                        bender_gcroot(bender_wrap_array(vs));
                        bender_array_push(vs, argv[i]);
                        va->data[i] = bender_wrap_array(vs);
                        bender_gc_barrier_array(va, va->data[i]);
                        bender_gcunroot(bender_wrap_array(vs));
                    } else if (vs->count < BENDER_PROFILE_VALSAMPLE) {
                        bender_array_push(vs, argv[i]);
                    } else {
                        /* Over the cap: the slot is open, not closed.
                         * Drop the set and mark it; consumers must
                         * fall back to boxed, never emit a huge set. */
                        va->data[i] = bender_wrap_true();
                    }
                }
            }
        }
        if (full && (at == (uint32_t) BENDER_TABLE || at == (uint32_t) BENDER_STRUCT)) {
            /* Stream D step A: record this table's KEY SET. Only
             * all-keyword key sets are recordable: a struct field needs
             * a stable C identifier, and a non-keyword key (number,
             * string, computed value) is the signature of a real
             * dictionary, which must stay boxed. Any such key marks the
             * slot open immediately rather than recording a partial
             * shape. The same scan also feeds the :keysets summary
             * (required = intersection, union) when that slot is live;
             * the two slots open independently. */
            int sh_live = NULL != sh && i < sh->count &&
                          !bender_checktype(sh->data[i], BENDER_BOOLEAN);
            int ks_live = NULL != ks && i < ks->count &&
                          !bender_checktype(ks->data[i], BENDER_BOOLEAN);
            if (sh_live || ks_live) {
                const BenderKV *kvs = NULL;
                int32_t cap = 0, cnt = 0;
                /* Collect keys in the table's own slot order, then
                 * compare order-insensitively below: two tables with
                 * the same keys can hash them into different slots,
                 * so raw order is not canonical. */
                Bender keybuf[BENDER_PROFILE_SHAPEMAXKEYS];
                int32_t nk = 0, j;
                int bad = 0;
                if (at == (uint32_t) BENDER_TABLE) {
                    BenderTable *t = bender_unwrap_table(argv[i]);
                    kvs = t->data;
                    cap = t->capacity;
                    cnt = t->count;
                } else {
                    const BenderKV *st = bender_unwrap_struct(argv[i]);
                    kvs = st;
                    cap = bender_struct_capacity(st);
                    cnt = bender_struct_length(st);
                }
                if (cnt > BENDER_PROFILE_SHAPEMAXKEYS) {
                    bad = 1;
                } else {
                    for (j = 0; j < cap && nk <= BENDER_PROFILE_SHAPEMAXKEYS; j++) {
                        if (bender_checktype(kvs[j].key, BENDER_NIL)) continue;
                        if (!bender_checktype(kvs[j].key, BENDER_KEYWORD)) { bad = 1; break; }
                        if (nk == BENDER_PROFILE_SHAPEMAXKEYS) { bad = 1; break; }
                        keybuf[nk++] = kvs[j].key;
                    }
                }
                if (sh_live) {
                    Bender slotsh = sh->data[i];
                    if (bad) {
                        sh->data[i] = bender_wrap_true();
                    } else {
                        BenderArray *shapes = bender_checktype(slotsh, BENDER_ARRAY)
                            ? bender_unwrap_array(slotsh) : NULL;
                        int found = 0;
                        int32_t si;
                        if (NULL != shapes) {
                            for (si = 0; si < shapes->count && !found; si++) {
                                BenderArray *cand = bender_unwrap_array(shapes->data[si]);
                                if (cand->count != nk) continue;
                                /* order-insensitive set compare */
                                int32_t a2, b2, matched = 0;
                                for (a2 = 0; a2 < nk; a2++) {
                                    for (b2 = 0; b2 < cand->count; b2++)
                                        if (bender_equals(keybuf[a2], cand->data[b2])) { matched++; break; }
                                }
                                if (matched == nk) found = 1;
                            }
                        }
                        if (!found) {
                            if (NULL != shapes && shapes->count >= BENDER_PROFILE_SHAPESAMPLE) {
                                sh->data[i] = bender_wrap_true();
                            } else {
                                BenderArray *kset = bender_array(nk);
                                bender_gcroot(bender_wrap_array(kset));
                                for (j = 0; j < nk; j++) bender_array_push(kset, keybuf[j]);
                                if (NULL == shapes) {
                                    shapes = bender_array(BENDER_PROFILE_SHAPESAMPLE);
                                    bender_gcroot(bender_wrap_array(shapes));
                                    bender_array_push(shapes, bender_wrap_array(kset));
                                    sh->data[i] = bender_wrap_array(shapes);
                                    bender_gc_barrier_array(sh, sh->data[i]);
                                    bender_gcunroot(bender_wrap_array(shapes));
                                } else {
                                    bender_array_push(shapes, bender_wrap_array(kset));
                                }
                                bender_gcunroot(bender_wrap_array(kset));
                            }
                        }
                    }
                }
                if (ks_live) {
                    /* AI-authored (S0.5) :keysets update. Keywords are
                     * interned, so key identity is bit identity. */
                    Bender slotks = ks->data[i];
                    if (bad) {
                        ks->data[i] = bender_wrap_true();
                    } else if (!bender_checktype(slotks, BENDER_ARRAY)) {
                        /* First observation: required = union = this set. */
                        BenderArray *pair = bender_array(2);
                        BenderArray *req, *uni;
                        bender_gcroot(bender_wrap_array(pair));
                        req = bender_array(nk);
                        bender_gcroot(bender_wrap_array(req));
                        uni = bender_array(nk);
                        bender_gcroot(bender_wrap_array(uni));
                        for (j = 0; j < nk; j++) {
                            bender_array_push(req, keybuf[j]);
                            bender_array_push(uni, keybuf[j]);
                        }
                        bender_array_push(pair, bender_wrap_array(req));
                        bender_array_push(pair, bender_wrap_array(uni));
                        ks->data[i] = bender_wrap_array(pair);
                        bender_gc_barrier_array(ks, ks->data[i]);
                        bender_gcunroot(bender_wrap_array(uni));
                        bender_gcunroot(bender_wrap_array(req));
                        bender_gcunroot(bender_wrap_array(pair));
                    } else {
                        BenderArray *pair = bender_unwrap_array(slotks);
                        BenderArray *req = bender_unwrap_array(pair->data[0]);
                        BenderArray *uni = bender_unwrap_array(pair->data[1]);
                        int32_t r, w = 0, a2, added = 0;
                        /* required := required intersect keys (in place, no
                         * allocation) */
                        for (r = 0; r < req->count; r++) {
                            int present = 0;
                            for (a2 = 0; a2 < nk; a2++)
                                if (bender_equals(req->data[r], keybuf[a2])) { present = 1; break; }
                            if (present) req->data[w++] = req->data[r];
                        }
                        req->count = w;
                        /* union := union + keys, open past the width cap */
                        for (a2 = 0; a2 < nk; a2++) {
                            int present = 0;
                            for (r = 0; r < uni->count; r++)
                                if (bender_equals(uni->data[r], keybuf[a2])) { present = 1; break; }
                            if (!present) added++;
                        }
                        if (uni->count + added > BENDER_PROFILE_SHAPEMAXKEYS) {
                            ks->data[i] = bender_wrap_true();
                        } else {
                            for (a2 = 0; a2 < nk; a2++) {
                                int present = 0;
                                for (r = 0; r < uni->count; r++)
                                    if (bender_equals(uni->data[r], keybuf[a2])) { present = 1; break; }
                                if (!present) bender_array_push(uni, keybuf[a2]);
                            }
                        }
                    }
                }
            }
        }
    }
}

/* Phase C: record a task-root invocation that bypasses CALL opcodes
 * (worker fibers are primed directly via bender_fiber, never through
 * JOP_CALL, so without this their rows show calls=0 and no params).
 * Mirrors the opcode hook exactly. Fiber-root tasks keep return-only
 * records (a resume is not a call). */
void bender_profile_task_call(BenderFunction *func, const Bender *argv, int32_t argc) {
    if (NULL != bender_vm.profile_table)
        bender_profile_call(func, argv, argc);
}

/* Record the executed successor after the original quantum poll. The frame
 * already has a profile entry from its call; cache misses only look up that
 * entry and never allocate or trigger a collection at the branch. */
static void bender_profile_edge(BenderFunction *func, int32_t pc, int taken) {
    if (pc < 0 || pc >= BENDER_PROFILE_EDGE_MAXPC ||
        func->def->bytecode_length > BENDER_PROFILE_EDGE_MAXPC) return;
    if (!bender_profile_event_sampled()) return;
    BenderProfileCache *hit = bender_profile_hit(func);
    BenderArray *edges = NULL;
    if (NULL != hit) {
        edges = hit->edges;
    } else {
        BenderTable *entry = bender_profile_lookup(func);
        if (NULL != entry) {
            Bender edge = bender_table_get(entry, bender_ckeywordv("edges"));
            if (bender_checktype(edge, BENDER_ARRAY)) edges = bender_unwrap_array(edge);
        }
    }
    if (NULL != edges && pc < func->def->bytecode_length &&
        edges->count == func->def->bytecode_length * 2) {
        int32_t index = pc * 2 + !!taken;
        int64_t count = bender_unwrap_integer(edges->data[index]);
        if (count < INT32_MAX)
            edges->data[index] = bender_wrap_integer(count + 1);
    }
}

#define vm_profile_edge(taken) do { \
    if (BENDER_UNLIKELY(NULL != bender_vm.profile_table)) \
        bender_profile_edge(func, (int32_t)(pc - func->def->bytecode), (taken)); \
} while (0)

/* Observe the receiver BEFORE a potentially effectful read: bender_in/get
 * may raise or invoke user code. The observation itself is allocation-free,
 * uses only type and length, and does not change the VM PC. */
static void bender_profile_receiver(BenderFunction *func, int32_t pc, Bender receiver) {
    if (pc < 0 || pc >= func->def->bytecode_length ||
        func->def->bytecode_length > BENDER_PROFILE_EDGE_MAXPC) return;
    if (!bender_profile_event_sampled()) return;
    BenderProfileCache *hit = bender_profile_hit(func);
    BenderArray *sites = NULL;
    BenderArray *sizes = NULL;
    if (NULL != hit) {
        sites = hit->receivers;
        sizes = hit->read_lengths;
    } else {
        BenderTable *entry = bender_profile_lookup(func);
        if (NULL != entry) {
            Bender field = bender_table_get(entry, bender_ckeywordv("receivers"));
            if (bender_checktype(field, BENDER_ARRAY)) sites = bender_unwrap_array(field);
            if (bender_vm.profile_wpo) {
                field = bender_table_get(entry, bender_ckeywordv("wpo-lengths"));
                if (bender_checktype(field, BENDER_ARRAY)) sizes = bender_unwrap_array(field);
            }
        }
    }
    if (NULL != sites && sites->count == func->def->bytecode_length) {
        uint32_t mask = (uint32_t) bender_unwrap_integer(sites->data[pc]);
        mask |= 1u << (uint32_t) bender_type(receiver);
        sites->data[pc] = bender_wrap_integer((int64_t) mask);
        if (sizes)
            bender_profile_wpo_read(sizes, pc, func->def->bytecode[pc], receiver);
    }
}

#define vm_profile_receiver(receiver) do { \
    if (BENDER_UNLIKELY(NULL != bender_vm.profile_table)) \
        bender_profile_receiver(func, (int32_t)(pc - func->def->bytecode), (receiver)); \
} while (0)

/* Record (callerDef, callPC) -> callee NAME attribution for the caller's
 * :calledges slot. Shaping evidence only, exactly like :elems: it tells the
 * build at WHICH call PCs a native continuation guard is worth emitting. It
 * authorizes nothing -- the emitted guard still proves the live callee
 * (§3 of docs/internals/native-continuation-design.md), so a stale or wrong
 * slot can only cost performance, never correctness.
 *
 * Bounded exactly like :edges/:receivers (BENDER_PROFILE_EDGE_MAXPC), and
 * lookup-only: it never creates a profile entry. A caller that has not been
 * profiled yet simply records nothing. The one allocation is the 3-element
 * monomorphic record, created at most once per PC. */
static void bender_profile_calledge(BenderFunction *func, int32_t pc, BenderFunction *callee,
                                   int native) {
    if (pc < 0 || pc >= func->def->bytecode_length ||
        func->def->bytecode_length > BENDER_PROFILE_EDGE_MAXPC) return;
    if (!bender_profile_event_sampled()) return;
    BenderProfileCache *hit = bender_profile_hit(func);
    BenderArray *sites = NULL;
    if (NULL != hit) {
        sites = hit->pce;
    } else {
        BenderTable *entry = bender_profile_lookup(func);
        if (NULL != entry) {
            Bender field = bender_table_get(entry, bender_ckeywordv("calledges"));
            if (bender_checktype(field, BENDER_ARRAY)) sites = bender_unwrap_array(field);
        }
    }
    if (NULL == sites || sites->count != func->def->bytecode_length) return;
    Bender slot = sites->data[pc];
    /* Already open: nothing more to learn at this PC. Booleans can never be
     * a recorded record, so `true` is an unambiguous marker (the same
     * discipline as :vals / :shapes). */
    if (bender_checktype(slot, BENDER_BOOLEAN)) return;
    /* An unnamed callee cannot be resolved by the build's name-keyed
     * selection, so it opens the slot rather than being recorded. */
    const uint8_t *name = callee->def->name;
    if (NULL == name || (bender_vm.profile_wpo && !bender_string_length(name))) {
        sites->data[pc] = bender_wrap_true();
        return;
    }
    /* Legacy profiles count descriptor availability, while WPO counts
     * the dispatches actually taken through the native continuation. */
    if (!bender_vm.profile_wpo) native = NULL != callee->def->native_code;
    if (bender_checktype(slot, BENDER_ARRAY)) {
        BenderArray *rec = bender_unwrap_array(slot);
        if (rec->count != 3) return;
        if (bender_unwrap_string(rec->data[0]) != name &&
                !bender_string_equal(bender_unwrap_string(rec->data[0]), name)) {
            sites->data[pc] = bender_wrap_true();
            return;
        }
        int64_t total = bender_unwrap_integer(rec->data[1]);
        if (total < INT32_MAX) rec->data[1] = bender_wrap_integer(total + 1);
        if (native) {
            int64_t nat = bender_unwrap_integer(rec->data[2]);
            if (nat < INT32_MAX) rec->data[2] = bender_wrap_integer(nat + 1);
        }
        return;
    }
    /* First observation at this PC. Root the floating record: the pushes
     * below can collect, and the slot store happens only afterwards. */
    BenderArray *rec = bender_array(3);
    bender_gcroot(bender_wrap_array(rec));
    bender_array_push(rec, bender_wrap_string(name));
    bender_array_push(rec, bender_wrap_integer(1));
    bender_array_push(rec, bender_wrap_integer(native));
    sites->data[pc] = bender_wrap_array(rec);
    bender_gc_barrier_array(sites, sites->data[pc]);
    bender_gcunroot(bender_wrap_array(rec));
}

static void bender_profile_return(BenderFunction *func, Bender retval) {
    BenderProfileCache *hit = bender_profile_hit(func);
    if (NULL == hit) {
        bender_profile_entry(func);
        hit = bender_profile_hit(func);
    }
    hit->rets |= (1u << (uint32_t) bender_type(retval));
}

/* AI-authored (P10 Phase C): boundary recorder for native frames running
 * during profiling. Deliberately NO lock/try wrapper (unlike leaf-observe,
 * whose args are unrooted C locals): boundary args live in rooted frame
 * slots / the GC-scanned pending-arg area, exactly as at VM JOP_CALL,
 * which records unlocked today (push, record, maybe_collect). Hit-path
 * allocations (first-seen signature/vals/shapes records) follow the same
 * rooting discipline as on that path, and in-tree finalizers are C-only,
 * so no Bender reentrancy can interleave. Signals propagate naturally. */
BENDER_API void bender_profile_record_call(BenderFunction *func, const Bender *argv, int32_t argc) {
    if (NULL == bender_vm.profile_table || NULL == func) return;
    bender_profile_call(func, argv, argc);
}

BENDER_API void bender_profile_record_return(BenderFunction *func, Bender retval) {
    if (NULL == bender_vm.profile_table || NULL == func) return;
    bender_profile_return(func, retval);
}

/* The state is caller-owned: payload modified across longjmp is outside
 * this setjmp activation, rather than an indeterminate automatic object. */
static BenderSignal bender_native_leaf_sample(BenderTryState *state,
        BenderFunction *func, const Bender *args, Bender result) {
    BenderSignal signal = bender_try(state);
    if (!signal) {
        bender_vm.gc_alloc_ctx = NULL;
        bender_vm.fiber = NULL;
#ifdef BENDER_NATIVE_LEAF_OBSERVE_TEST
        extern void bender_native_leaf_observe_test(void);
        bender_native_leaf_observe_test();
#endif
        bender_profile_call(func, args, 2);
        bender_profile_return(func, result);
    }
    return signal;
}

/* AI-authored logical observation for the completed pure native subset.
 * This is not a VM frame, edge, operation or timing event. Profiling errors
 * propagate; raw arithmetic already completed and must never be replayed. */
void bender_native_leaf_observe(BenderCFunction key, int32_t argc,
                                const Bender *argv, Bender result) {
    if (NULL == bender_vm.profile_table) return;
    Bender original = bender_native_leaf_original(key);
    if (!bender_checktype(original, BENDER_FUNCTION) || argc != 2 ||
            !bender_checktype(argv[0], BENDER_NUMBER) ||
            !bender_checktype(argv[1], BENDER_NUMBER) ||
            !bender_checktype(result, BENDER_NUMBER))
        bender_panic("native pure leaf observation refused");
    BenderFunction *func = bender_unwrap_function(original);
    const Bender args[2] = {argv[0], argv[1]};
    const Bender retval = result;
    BenderFiber *saved_alloc = bender_vm.gc_alloc_ctx;
    int lock = bender_gclock();
    BenderTryState state;
    /* Only profiler-owned primitive tag/count/range metadata is allocated.
     * No Bender callbacks/frames/switches; GC remains suspended while hidden. */
    BenderSignal signal = bender_native_leaf_sample(&state, func, args, retval);
    bender_restore(&state);
    bender_vm.gc_alloc_ctx = saved_alloc;
    bender_gcunlock(lock);
    if (signal) bender_signalv(signal, state.payload);
}

void bender_profile_start(void) {
    bender_profile_flush();
    bender_vm.profile_wpo = 0;
#ifdef BENDER_NATIVE_EXECUTORS
    bender_native_gate_refresh();
#endif
    bender_vm.profile_table = bender_table(0);
    bender_native_calls_refresh(); /* AI-authored: light calls step aside while profiling */
    memset(bender_profile_cache, 0, sizeof(bender_profile_cache));
    bender_profile_event_tick = 0;
}

static void bender_profile_maybe_stats(void) {
    if (NULL != getenv("BENDER_PROFILE_STATS")) {
        fprintf(stderr, "profile cache: %llu hits %llu misses (%.1f%% hit)\n",
                bender_profile_hits, bender_profile_misses,
                100.0 * bender_profile_hits /
                    (bender_profile_hits + bender_profile_misses + 1e-9));
        bender_profile_hits = bender_profile_misses = 0;
    }
}

/* Copy each entry's still-live weak :funcref back into :func (see the
 * weak :func note above). Only after a full collection: weak entries are
 * judged at majors, so a minor may have freed (quarantined) a referent that
 * the weak table still names. */
static void bender_profile_materialize_funcs(BenderTable *pt) {
    int32_t i;
    for (i = 0; i < pt->capacity; i++) {
        const BenderKV *kv = pt->data + i;
        Bender ref, f;
        BenderTable *e;
        if (bender_checktype(kv->key, BENDER_NIL) || !bender_checktype(kv->value, BENDER_TABLE)) continue;
        e = bender_unwrap_table(kv->value);
        ref = bender_table_get(e, bender_ckeywordv("funcref"));
        if (!bender_checktype(ref, BENDER_TABLE)) continue;
        f = bender_table_get(bender_unwrap_table(ref), bender_ckeywordv("f"));
        if (bender_checktype(f, BENDER_FUNCTION))
            bender_table_put_raw(e, bender_ckeywordv("func"), f);
    }
}

/* debug/profile-stop under a GC suspension (BENDER_PROFILE_STOP_SUSPENDED,
 * default on, read once). bender_collect does nothing while gc_suspend > 0,
 * so the weak :funcref entries were never judged, and the copy-back could
 * put a closure a minor had already freed (quarantined) into :func. With
 * collection suspended the copy-back is skipped: each entry keeps its weak
 * :funcref, which later majors judge as usual. */
static int bender_profile_stop_suspended_guard_on(void) {
    static volatile int on = -1;
    if (on < 0) {
        const char *v = getenv("BENDER_PROFILE_STOP_SUSPENDED");
        on = !(v && v[0] == '0' && v[1] == 0);
    }
    return on;
}

Bender bender_profile_stop(void) {
    BenderTable *pt = bender_vm.profile_table;
    bender_profile_flush();
    if (NULL != pt && bender_profile_weak_func_on()) {
        bender_collect();
        if (!(bender_vm.gc_suspend && bender_profile_stop_suspended_guard_on())) {
            bender_profile_materialize_funcs(pt);
        }
    }
    bender_vm.profile_table = NULL;
    bender_vm.profile_wpo = 0;
#ifdef BENDER_NATIVE_EXECUTORS
    bender_native_gate_refresh();
#endif
    bender_native_calls_refresh();
    memset(bender_profile_cache, 0, sizeof(bender_profile_cache));
    bender_profile_maybe_stats();
    return NULL == pt ? bender_wrap_nil() : bender_wrap_table(pt);
}

void bender_profile_reset(void) {
    if (NULL != bender_vm.profile_table) {
        bender_profile_flush();
        bender_vm.profile_table = bender_table(0);
        memset(bender_profile_cache, 0, sizeof(bender_profile_cache));
        /* P10 Phase C: reset is a profile_table writer; refresh the
         * generated-code-visible word like start/stop/deinit do. */
        bender_native_calls_refresh();
    }
}

/* Serialize the profile as Bender data: @[[source line name]
 * {:calls n :params [[:number :string] ...] :rets [...] :mins [...]
 * :maxs [...]}], with one entry per observed function. Type sets
 * decode to keyword lists; mins/maxs carry observed number ranges
 * (nil where unobserved). */
static Bender bender_profile_mask_types(uint32_t m) {
    BenderArray *a = bender_array(4);
    int t;
    for (t = 0; t < 16; t++) {
        if (m & (1u << (uint32_t) t)) {
            bender_array_push(a, bender_ckeywordv(bender_type_names[t]));
        }
    }
    return bender_wrap_array(a);
}

/* Build the dump row array for this VM's live profile table (empty
 * when inactive). Caller roots the result across further allocation.
 * Shared by bender_profile_dump and cross-thread harvest (Phase C). */
BenderArray *bender_profile_rows(void) {
    BenderTable *pt = bender_vm.profile_table;
    BenderArray *out = bender_array(0);
    bender_profile_flush();
    if (NULL == pt) return out;
    bender_gcroot(bender_wrap_array(out));
    {
        const BenderKV *kvs;
        int32_t cap, count, i;
        bender_dictionary_view(bender_wrap_table(pt), &kvs, &count, &cap);
        for (i = 0; i < cap; i++) {
            const BenderKV *kv = kvs + i;
            BenderTable *e;
            BenderFunction *func;
            BenderFuncDef *def;
            BenderArray *row, *params;
            BenderArray *pa;
            int32_t j, n;
            if (bender_checktype(kv->key, BENDER_NIL)) continue;
            e = bender_unwrap_table(kv->value);
            row = bender_array(2);
            bender_gcroot(bender_wrap_array(row));
            {
                BenderArray *id = bender_array(3);
                bender_gcroot(bender_wrap_array(id));
                if (bender_checktype(bender_table_get(e, bender_ckeywordv("funcref")), BENDER_TABLE)) {
                    /* Weak :func entry: identity recorded at creation. */
                    bender_array_push(id, bender_table_get(e, bender_ckeywordv("id-source")));
                    bender_array_push(id, bender_table_get(e, bender_ckeywordv("id-line")));
                    bender_array_push(id, bender_table_get(e, bender_ckeywordv("id-name")));
                } else {
                    func = bender_unwrap_function(bender_table_get(e, bender_ckeywordv("func")));
                    def = func->def;
                    bender_array_push(id, bender_profile_id_source(def));
                    bender_array_push(id, bender_wrap_integer(bender_profile_id_line(def)));
                    bender_array_push(id, bender_profile_id_name(def));
                }
                bender_array_push(row, bender_wrap_array(id));
                bender_gcunroot(bender_wrap_array(id));
            }
            {
                BenderTable *info = bender_table(3);
                int64_t calls = bender_unwrap_integer(bender_table_get(e, bender_ckeywordv("calls")));
                uint32_t rm = (uint32_t) bender_unwrap_integer(bender_table_get(e, bender_ckeywordv("rets")));
                bender_gcroot(bender_wrap_table(info));
                bender_table_put(info, bender_ckeywordv("calls"), bender_wrap_integer(calls));
                if (bender_vm.profile_wpo) bender_profile_wpo_export(info, e);
                {
                    /* Generation 0 (pre-increment codegen) rows stay exactly
                     * as before: absence means generation 0 to readers. */
                    Bender gen = bender_table_get(e, bender_ckeywordv("codegen"));
                    if (bender_checkint(gen) && bender_unwrap_integer(gen) != 0)
                        bender_table_put(info, bender_ckeywordv("codegen"), gen);
                }
                {
                    Bender edges = bender_table_get(e, bender_ckeywordv("edges"));
                    if (bender_checktype(edges, BENDER_ARRAY)) {
                        /* P10 Phase B: scale sampled edge counts back up. */
                        if (!bender_vm.profile_wpo && bender_profile_event_tick >= 4096) {
                            BenderArray *raw = bender_unwrap_array(edges);
                            BenderArray *scaled = bender_array(raw->count);
                            int32_t ei;
                            bender_gcroot(bender_wrap_array(scaled));
                            for (ei = 0; ei < raw->count; ei++) {
                                int64_t c = bender_unwrap_integer(raw->data[ei]);
                                int64_t sc = c > (INT64_MAX / 16) ? INT64_MAX : c * 16;
                                if (sc > INT32_MAX) sc = INT32_MAX;
                                bender_array_push(scaled, bender_wrap_integer(sc));
                            }
                            bender_table_put(info, bender_ckeywordv("edges"),
                                             bender_wrap_array(scaled));
                            bender_table_put(info, bender_ckeywordv("sampled"),
                                             bender_wrap_integer(16));
                            bender_gcunroot(bender_wrap_array(scaled));
                        } else {
                            bender_table_put(info, bender_ckeywordv("edges"), edges);
                        }
                    }
                    Bender receiver = bender_table_get(e, bender_ckeywordv("receivers"));
                    if (bender_checktype(receiver, BENDER_ARRAY)) {
                        BenderArray *raw = bender_unwrap_array(receiver);
                        BenderArray *decoded = bender_array(raw->count);
                        bender_gcroot(bender_wrap_array(decoded));
                        for (int32_t ri = 0; ri < raw->count; ri++) {
                            uint32_t mask = (uint32_t) bender_unwrap_integer(raw->data[ri]);
                            bender_array_push(decoded, mask ? bender_profile_mask_types(mask) : bender_wrap_nil());
                        }
                        bender_table_put(info, bender_ckeywordv("receivers"), bender_wrap_array(decoded));
                        bender_gcunroot(bender_wrap_array(decoded));
                    }
                    /* Call-edge attribution per original bytecode PC:
                     * nil = unobserved, [name total native] = the single
                     * observed callee name, :open = polymorphic/unnamed.
                     * Same dump discipline as :vals / :shapes. */
                    Bender ce = bender_table_get(e, bender_ckeywordv("calledges"));
                    if (bender_checktype(ce, BENDER_ARRAY)) {
                        BenderArray *raw = bender_unwrap_array(ce);
                        BenderArray *decoded = bender_array(raw->count);
                        bender_gcroot(bender_wrap_array(decoded));
                        for (int32_t ci = 0; ci < raw->count; ci++) {
                            Bender slot = raw->data[ci];
                            if (bender_checktype(slot, BENDER_BOOLEAN))
                                bender_array_push(decoded, bender_ckeywordv("open"));
                            else if (!bender_vm.profile_wpo && bender_profile_event_tick >= 4096 &&
                                     bender_checktype(slot, BENDER_ARRAY)) {
                                /* P10 Phase B: scaled copy of the record. */
                                BenderArray *rec = bender_unwrap_array(slot);
                                if (rec->count == 3) {
                                    BenderArray *copy = bender_array(3);
                                    int64_t tot = bender_unwrap_integer(rec->data[1]);
                                    int64_t nat = bender_unwrap_integer(rec->data[2]);
                                    bender_gcroot(bender_wrap_array(copy));
                                    bender_array_push(copy, rec->data[0]);
                                    bender_array_push(copy, bender_wrap_integer(
                                        tot * 16 > INT32_MAX ? INT32_MAX : tot * 16));
                                    bender_array_push(copy, bender_wrap_integer(
                                        nat * 16 > INT32_MAX ? INT32_MAX : nat * 16));
                                    bender_array_push(decoded, bender_wrap_array(copy));
                                    bender_gcunroot(bender_wrap_array(copy));
                                } else {
                                    bender_array_push(decoded, slot);
                                }
                            }
                            else
                                bender_array_push(decoded, slot);
                        }
                        bender_table_put(info, bender_ckeywordv("calledges"), bender_wrap_array(decoded));
                        bender_gcunroot(bender_wrap_array(decoded));
                    }
                }
                {
                    Bender sig = bender_table_get(e, bender_ckeywordv("signatures"));
                    if (bender_checktype(sig, BENDER_BOOLEAN)) {
                        bender_table_put(info, bender_ckeywordv("signatures"), bender_ckeywordv("open"));
                    } else {
                        BenderArray *hist = bender_unwrap_array(sig);
                        BenderArray *decoded = bender_array(hist->count);
                        int32_t si;
                        bender_gcroot(bender_wrap_array(decoded));
                        for (si = 0; si < hist->count; si++) {
                            BenderArray *raw = bender_unwrap_array(hist->data[si]);
                            BenderArray *tags = bender_unwrap_array(raw->data[0]);
                            BenderArray *types = bender_array(tags->count);
                            BenderArray *pair;
                            int32_t ti;
                            bender_gcroot(bender_wrap_array(types));
                            pair = bender_array(2);
                            bender_gcroot(bender_wrap_array(pair));
                            for (ti = 0; ti < tags->count; ti++)
                                bender_array_push(types, bender_ckeywordv(
                                    bender_type_names[bender_unwrap_integer(tags->data[ti])]));
                            bender_array_push(pair, bender_wrap_array(types));
                            bender_array_push(pair, raw->data[1]);
                            bender_array_push(decoded, bender_wrap_array(pair));
                            bender_gcunroot(bender_wrap_array(pair));
                            bender_gcunroot(bender_wrap_array(types));
                        }
                        bender_table_put(info, bender_ckeywordv("signatures"), bender_wrap_array(decoded));
                        bender_gcunroot(bender_wrap_array(decoded));
                    }
                }
                params = bender_array(0);
                bender_gcroot(bender_wrap_array(params));
                pa = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("params")));
                n = pa->count;
                for (j = 0; j < n; j++) {
                    uint32_t m = (uint32_t) bender_unwrap_integer(pa->data[j]);
                    if (m) bender_array_push(params, bender_profile_mask_types(m));
                }
                bender_table_put(info, bender_ckeywordv("params"), bender_wrap_array(params));
                bender_gcunroot(bender_wrap_array(params));
                {
                    BenderArray *elems = bender_array(0);
                    BenderArray *ea = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("elems")));
                    n = ea->count;
                    for (j = 0; j < n; j++) {
                        uint32_t m = (uint32_t) bender_unwrap_integer(ea->data[j]);
                        if (m) bender_array_push(elems, bender_profile_mask_types(m));
                        else bender_array_push(elems, bender_wrap_nil());
                    }
                    bender_table_put(info, bender_ckeywordv("elems"), bender_wrap_array(elems));
                }
                {
                    /* Range evidence: observed min/max per param slot;
                     * unobserved slots serialize as nil (sentinels). */
                    BenderArray *mins = bender_array(0);
                    BenderArray *maxs = bender_array(0);
                    BenderArray *mn = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("mins")));
                    BenderArray *mx = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("maxs")));
                    n = mn->count;
                    for (j = 0; j < n; j++) {
                        double lo = bender_unwrap_number(mn->data[j]);
                        double hi = bender_unwrap_number(mx->data[j]);
                        if (lo <= hi) {
                            /* Non-finite bounds serialize as tagged
                             * strings: the printer emits bare inf/-inf,
                             * which parse reads back as a symbol and
                             * killed every profile re-load (unknown
                             * symbol inf). callgraph maps the strings
                             * back to float infinities. NaN never
                             * reaches here (lo <= hi fails -> nil). */
                            if (isinf(lo)) {
                                bender_array_push(mins,
                                    bender_cstringv(lo < 0 ? "-inf" : "inf"));
                            } else {
                                bender_array_push(mins, bender_wrap_number(lo));
                            }
                            if (isinf(hi)) {
                                bender_array_push(maxs,
                                    bender_cstringv(hi < 0 ? "-inf" : "inf"));
                            } else {
                                bender_array_push(maxs, bender_wrap_number(hi));
                            }
                        } else {
                            bender_array_push(mins, bender_wrap_nil());
                            bender_array_push(maxs, bender_wrap_nil());
                        }
                    }
                    bender_table_put(info, bender_ckeywordv("mins"), bender_wrap_array(mins));
                    bender_table_put(info, bender_ckeywordv("maxs"), bender_wrap_array(maxs));
                }
                {
                    /* Phase 4B value evidence: nil = unobserved, the
                     * value array itself (strings/keywords/symbols
                     * pretty-print cleanly), true = open (dumped as
                     * :open for readability). */
                    BenderArray *valsv = bender_array(0);
                    BenderArray *va = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("vals")));
                    n = va->count;
                    for (j = 0; j < n; j++) {
                        Bender vv = va->data[j];
                        if (bender_checktype(vv, BENDER_NIL))
                            bender_array_push(valsv, bender_wrap_nil());
                        else if (bender_checktype(vv, BENDER_BOOLEAN))
                            bender_array_push(valsv, bender_ckeywordv("open"));
                        else
                            bender_array_push(valsv, vv);
                    }
                    bender_table_put(info, bender_ckeywordv("vals"), bender_wrap_array(valsv));
                }
                {
                    /* Stream D step A shape evidence: nil = unobserved,
                     * an array of key-arrays = the distinct observed
                     * key sets, :open = too many shapes / too wide /
                     * non-keyword keys (consumer must keep it boxed).
                     * Same dump discipline as :vals above. */
                    BenderArray *shv = bender_array(0);
                    BenderArray *sh = bender_unwrap_array(bender_table_get(e, bender_ckeywordv("shapes")));
                    n = sh->count;
                    for (j = 0; j < n; j++) {
                        Bender vv = sh->data[j];
                        if (bender_checktype(vv, BENDER_NIL))
                            bender_array_push(shv, bender_wrap_nil());
                        else if (bender_checktype(vv, BENDER_BOOLEAN))
                            bender_array_push(shv, bender_ckeywordv("open"));
                        else
                            bender_array_push(shv, vv);
                    }
                    bender_table_put(info, bender_ckeywordv("shapes"), bender_wrap_array(shv));
                }
                {
                    /* AI-authored (S0.5) key-set summary: nil =
                     * unobserved, [required union] keyword arrays, :open.
                     * Same dump discipline as :shapes above. */
                    Bender ksv = bender_table_get(e, bender_ckeywordv("keysets"));
                    if (bender_checktype(ksv, BENDER_ARRAY)) {
                        BenderArray *ksa = bender_unwrap_array(ksv);
                        BenderArray *ksout = bender_array(ksa->count);
                        bender_gcroot(bender_wrap_array(ksout));
                        for (j = 0; j < ksa->count; j++) {
                            Bender vv = ksa->data[j];
                            if (bender_checktype(vv, BENDER_BOOLEAN))
                                bender_array_push(ksout, bender_ckeywordv("open"));
                            else
                                bender_array_push(ksout, vv);
                        }
                        bender_table_put(info, bender_ckeywordv("keysets"), bender_wrap_array(ksout));
                        bender_gcunroot(bender_wrap_array(ksout));
                    }
                }
                bender_table_put(info, bender_ckeywordv("rets"), bender_profile_mask_types(rm));
                bender_array_push(row, bender_wrap_table(info));
                bender_gcunroot(bender_wrap_table(info));
            }
            bender_array_push(out, bender_wrap_array(row));
            bender_gcunroot(bender_wrap_array(row));
        }
    }
    bender_gcunroot(bender_wrap_array(out));
    return out;
}

void bender_profile_dump(const char *path) {
    BenderArray *out;
    BenderBuffer *buf;
    FILE *f;
    if (NULL == bender_vm.profile_table) bender_panic("profiling not active");
    out = bender_profile_rows();
    bender_gcroot(bender_wrap_array(out));
    buf = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(buf));
    bender_pretty(buf, 8, BENDER_PRETTY_NOTRUNC, bender_wrap_array(out));
    if (bender_vm.profile_wpo) bender_vm.profile_wpo_checksum = bender_profile_wpo_checksum(buf);
    f = fopen(path, "wb");
    if (NULL == f) bender_panicf("could not open profile output %s", path);
    fwrite(buf->data, 1, (size_t) buf->count, f);
    fputc('\n', f);
    fclose(f);
    bender_gcunroot(bender_wrap_buffer(buf));
    bender_gcunroot(bender_wrap_array(out));
}

/* AI-authored: one-time read of the native run-time switches (see the
 * call in bender_init). The claim is an atomic increment, so exactly one
 * thread stores the values. A VM that initializes
 * concurrently with the first one, before its stores land, may briefly
 * run with the defaults (both switches on). That is exact either way:
 * every fast path these masks guard is a verified equivalent of the path
 * it skips. */
static void native_switches_once(void) {
    static volatile BenderAtomicInt claimed = 0;
    if (bender_atomic_inc(&claimed) != 1) return;
    const char *s3 = getenv("BENDER_NATIVE_S3LITE");
    if (NULL != s3) bender_native_s3lite = atoi(s3);
    const char *s1 = getenv("BENDER_NATIVE_S1A");
    if (NULL != s1) bender_native_s1a = atoi(s1);
    const char *fd = getenv("BENDER_NATIVE_FORCE_DEOPT");
    if (NULL != fd) bender_native_force_deopt = atoi(fd);
    const char *s1b = getenv("BENDER_NATIVE_S1B");
    if (NULL != s1b) bender_native_s1b = atoi(s1b);
    const char *s4 = getenv("BENDER_NATIVE_S4");
    if (NULL != s4) bender_native_s4 = atoi(s4);
#if BENDER_NATIVE_DIVIDE_AVAILABLE
    bender_native_divide_init();
#endif
}

/* AI-authored (native_redirect.h): Tier-A deopt redirect, out of line.
 * The JOP_CALL/JOP_TAILCALL cfunction paths only test the REDIRECTED frame
 * flag; everything a redirect then does lives in vm_redirect_call (defined
 * after run_vm, outside the hot section), so the hot call path compiles as
 * it did before redirects existed: an in-run_vm label that re-entered the
 * function-call path cost the --no-jit matrix_statistics_loops row ~11%
 * through code layout / register allocation alone. */
#define VM_REDIRECT_VALUE 0       /* *io is the call's value; maybe_collect */
#define VM_REDIRECT_VALUE_NOGC 1  /* *io is a call_nonfn value; no collect */
#define VM_REDIRECT_ENTERED 2     /* a Bender function frame was pushed */
static int vm_redirect_call(BenderFiber *fiber, Bender *io, BenderFunction *caller,
                            uint32_t *pc, int tail);

/* AI-authored layout probe (inert by default; see src/core/layout.h). */
BENDER_LAYOUT_PAD_HERE(bender_layout_probe_pad)

/* AI-authored: sets run_vm's page offset (BENDER_HOT_ENTRY_PHASE). */
BENDER_HOT_ENTRY_PAD_HERE(bender_hot_entry_pad)

/* Interpreter main loop. AI-authored placement: at page offset
 * BENDER_HOT_ENTRY_PHASE inside the hot text region (src/core/layout.h). */
BENDER_HOT BENDER_HOT_ENTRY static BenderSignal run_vm(BenderFiber *fiber, Bender in) {
#ifdef BENDER_NATIVE_EXECUTORS
    /* New resume: invalidate cached whole-definition validation verdicts.
     * Any change to a definition made between resumes (debugger
     * breakpoints, raw C edits while parked) is re-detected by the full
     * exact compare at this resume's first native region entry. */
    bender_vm.native_epoch++;
#endif

    /* opcode -> label lookup if using clang/GCC */
#ifdef BENDER_USE_COMPUTED_GOTOS
    /* All byte values, including debugger-marked opcodes, are valid indices. */
    static void *op_lookup[VM_LOOKUP_SIZE] = {
        VM_OP_LIST(VM_OP_LOOKUP_ENTRY)
        [JOP_INSTRUCTION_COUNT ... 255] = &&label_unknown_op,
#ifdef VM_NATIVE_INDEXED
        /* nslow == 256: the native-entry slow path (vm_native_sync). */
        [256 ... 511] = &&vm_native_slow,
#endif
    };
#endif

    /* Interpreter state */
    register Bender *stack;
    register uint32_t *pc;
    register BenderFunction *func;
#ifdef BENDER_NATIVE_EXECUTORS
    /* AI-authored (native-regression fix): per-frame native-entry hint,
     * see vm_native_attach (vm_native_attach.h). Set at every
     * frame-install/attach point; 2 after a native exit. */
    int native_here = 0;
    /* AI-authored (P3h): dispatch selector, see vm_native_sync(). */
    unsigned nslow = 0;
#endif

    /* NOTE: Flag smuggling! We "smuggle" the fiber sigal in the gc.flags field instead of the usual flags field */
    if (fiber->flags & BENDER_FIBER_RESUME_SIGNAL) {
        /* Get the signal */
        BenderSignal sig = (fiber->gc.flags & BENDER_FIBER_STATUS_MASK) >> BENDER_FIBER_STATUS_OFFSET;
        /* Clear the signal */
        fiber->gc.flags &= ~BENDER_FIBER_STATUS_MASK;
        fiber->flags &= ~BENDER_FIBER_RESUME_SIGNAL;
        bender_vm.return_reg[0] = in;
        return sig;
    }

    vm_restore();

    if (fiber->flags & BENDER_FIBER_DID_LONGJUMP) {
        if (bender_fiber_frame(fiber)->func == NULL) {
            /* Inside a c function */
            bender_fiber_popframe(fiber);
            vm_restore();
        }
        /* Check if we were at a tail call instruction. If so, do implicit return */
        if ((*pc & 0xFF) == JOP_TAILCALL) {
            /* Tail call resume */
            int entrance_frame = bender_stack_frame(stack)->flags & BENDER_STACKFRAME_ENTRANCE;
            bender_fiber_popframe(fiber);
            if (entrance_frame) {
                fiber->flags &= ~BENDER_FIBER_FLAG_MASK;
                vm_return(BENDER_SIGNAL_OK, in);
            }
            vm_restore();
        }
    }

    if (!(fiber->flags & BENDER_FIBER_RESUME_NO_USEVAL)) stack[A] = in;
    if (!(fiber->flags & BENDER_FIBER_RESUME_NO_SKIP)) pc++;

    uint8_t first_opcode = *pc & ((fiber->flags & BENDER_FIBER_BREAKPOINT) ? 0x7F : 0xFF);

#ifdef BENDER_NATIVE_EXECUTORS
    int native_debug_bypass = fiber->flags & BENDER_FIBER_BREAKPOINT;
#endif
    fiber->flags &= ~BENDER_FIBER_FLAG_MASK;
    vm_native_attach(); /* C1: every resume and C-to-VM call enters here */
#ifdef BENDER_NATIVE_EXECUTORS
    if (!native_debug_bypass) {
        vm_native_body();
        first_opcode = *pc & 0xFF;
    }
    vm_native_sync();
#endif

    /* Main interpreter loop. Semantically is a switch on
     * (*pc & 0xFF) inside of an infinite loop. */
    VM_START();

    VM_DEFAULT();
    fiber->flags |= BENDER_FIBER_BREAKPOINT | BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    vm_return(BENDER_SIGNAL_DEBUG, bender_wrap_nil());

#ifdef BENDER_VM_QREFILL
    /* AI-authored: shared quantum-expiry exit. On a refill, re-enter exactly
     * as the resume prologue above does (the refill already bumped
     * native_epoch): reload from the committed frame, probe lazy attachment,
     * then vm_next() runs the native-entry test and dispatches the unexecuted
     * instruction, whose poll is re-executed against the fresh budget. */
vm_quantum_exit:
    vm_commit();
    if (BENDER_QREFILL_TRY(fiber)) {
        vm_restore();
        vm_native_attach();
        vm_next();
    }
    fiber->flags |= (BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP);
    vm_return(BENDER_SIGNAL_INTERRUPT, bender_wrap_nil());

#endif
#ifdef BENDER_NATIVE_EXECUTORS
    /* AI-authored (P3h): the shared native-entry slow path (vm_native_sync):
     * the former per-dispatch vm_native(), then the dispatch count. */
vm_native_slow:
    vm_native_body();
    vm_native_sync();
    vm_count_tick();
    vm_dispatch_slow();
#endif
    VM_OP(JOP_NOOP)
    vm_pcnext();

    VM_OP(JOP_ERROR)
    vm_return(BENDER_SIGNAL_ERROR, stack[D]);

    VM_OP(JOP_TYPECHECK)
    vm_assert_types(stack[A], E);
    vm_pcnext();

    VM_OP(JOP_RETURN) {
        Bender retval = stack[D];
        int entrance_frame = bender_stack_frame(stack)->flags & BENDER_STACKFRAME_ENTRANCE;
        BenderFunction *retfunc = bender_stack_frame(stack)->func;
        bender_fiber_popframe(fiber);
        if (NULL != bender_vm.profile_table)
            bender_profile_return(retfunc, retval);
        if (entrance_frame) vm_return_no_restore(BENDER_SIGNAL_OK, retval);
        vm_restore();
        stack[A] = retval;
        BENDER_NATIVE_RETURN_GC_HOOK(fiber, 0, 0);
        maybe_collect();
        BENDER_NATIVE_RETURN_GC_HOOK(fiber, 0, 1);
        vm_attach_pcnext();
    }

    VM_OP(JOP_RETURN_NIL) {
        Bender retval = bender_wrap_nil();
        int entrance_frame = bender_stack_frame(stack)->flags & BENDER_STACKFRAME_ENTRANCE;
        BenderFunction *retfunc = bender_stack_frame(stack)->func;
        bender_fiber_popframe(fiber);
        if (NULL != bender_vm.profile_table)
            bender_profile_return(retfunc, retval);
        if (entrance_frame) vm_return_no_restore(BENDER_SIGNAL_OK, retval);
        vm_restore();
        stack[A] = retval;
        BENDER_NATIVE_RETURN_GC_HOOK(fiber, 0, 0);
        maybe_collect();
        BENDER_NATIVE_RETURN_GC_HOOK(fiber, 0, 1);
        vm_attach_pcnext();
    }

    VM_OP(JOP_ADD_IMMEDIATE)
    vm_binop_immediate(+);

    VM_OP(JOP_ADD)
    vm_binop_add();

    /* AI-authored guarded numeric aliases: declarations guide selection,
     * never unchecked unboxing. Reuse the generic checks and overload path. */
    VM_OP(JOP_ADD_NUM)
    vm_binop_add();
    VM_OP(JOP_SUBTRACT_NUM)
    vm_binop(-);
    VM_OP(JOP_MULTIPLY_NUM)
    vm_binop_mul();
    VM_OP(JOP_DIVIDE_NUM)
    vm_divide();
    VM_OP(JOP_SUBTRACT_IMMEDIATE)
    vm_binop_immediate(-);
    VM_OP(JOP_SUBTRACT)
    vm_binop(-);
    VM_OP(JOP_MULTIPLY_IMMEDIATE)
    vm_binop_immediate(*);
    VM_OP(JOP_MULTIPLY)
    vm_binop_mul();

    VM_OP(JOP_DIVIDE_IMMEDIATE)
    vm_divide_immediate();

    VM_OP(JOP_DIVIDE)
    vm_divide();

    VM_OP(JOP_DIVIDE_FLOOR) {
        Bender op1 = stack[B];
        Bender op2 = stack[C];
        if (bender_checktype(op1, BENDER_NUMBER) && bender_checktype(op2, BENDER_NUMBER)) {
            double x1 = bender_unwrap_number(op1);
            double x2 = bender_unwrap_number(op2);
            stack[A] = bender_wrap_number(floor(x1 / x2));
            vm_pcnext();
        } else {
            vm_commit();
            Bender a = bender_binop_call("div", "rdiv", op1, op2);
            stack = fiber->data + fiber->frame;
            stack[A] = a;
            vm_checkgc_pcnext();
        }
    }

    VM_OP(JOP_MODULO) {
        Bender op1 = stack[B];
        Bender op2 = stack[C];
        if (bender_checktype(op1, BENDER_NUMBER) && bender_checktype(op2, BENDER_NUMBER)) {
            double x1 = bender_unwrap_number(op1);
            double x2 = bender_unwrap_number(op2);
            if (x2 == 0) {
                stack[A] = bender_wrap_number(x1);
            } else {
                /* BENDER_FP_MUL: no fmsub contraction under gnu dialects (fp_order.h). */
                double intres = BENDER_FP_MUL(x2, floor(x1 / x2));
                stack[A] = bender_wrap_number(x1 - intres);
            }
            vm_pcnext();
        } else {
            vm_commit();
            Bender a = bender_binop_call("mod", "rmod", op1, op2);
            stack = fiber->data + fiber->frame;
            stack[A] = a;
            vm_checkgc_pcnext();
        }
    }

    VM_OP(JOP_REMAINDER) {
        Bender op1 = stack[B];
        Bender op2 = stack[C];
        if (bender_checktype(op1, BENDER_NUMBER) && bender_checktype(op2, BENDER_NUMBER)) {
            double x1 = bender_unwrap_number(op1);
            double x2 = bender_unwrap_number(op2);
            stack[A] = bender_wrap_number(bender_vm_rem(x1, x2));
            vm_pcnext();
        } else {
            vm_commit();
            Bender a = bender_binop_call("%", "r%", op1, op2);
            stack = fiber->data + fiber->frame;
            stack[A] = a;
            vm_checkgc_pcnext();
        }
    }

    VM_OP(JOP_BAND)
    vm_bitop(&);

    /* Fused (band x <const 0..255>). Mirrors JOP_BAND exactly, including
     * the int32-range check and the bender_mcall path for a non-numeric
     * operand, with the mask taken from the unsigned immediate. */
    VM_OP(JOP_BAND_IMMEDIATE)
    vm_bitop_uimmediate(&);

    VM_OP(JOP_BOR_IMMEDIATE)
    vm_bitop_uimmediate(|);

    VM_OP(JOP_BXOR_IMMEDIATE)
    vm_bitop_uimmediate(^);

    VM_OP(JOP_BOR)
    vm_bitop( |);

    VM_OP(JOP_BXOR)
    vm_bitop(^);

    VM_OP(JOP_BNOT) {
        Bender op = stack[E];
        if (bender_checktype(op, BENDER_NUMBER)) {
            stack[A] = bender_wrap_integer(~bender_unwrap_integer(op));
            vm_pcnext();
        } else {
            vm_commit();
            Bender a = bender_unary_call("~", op);
            stack = fiber->data + fiber->frame;
            stack[A] = a;
            vm_checkgc_pcnext();
        }
    }

    VM_OP(JOP_SHIFT_RIGHT_UNSIGNED)
    _vm_bitop(>>>, bender_ushr_binop_call, uint32_t, bender_checkuintrange, "32-bit unsigned integers", bender_ushr32(x1, x2));

    VM_OP(JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE)
    _vm_bitop_immediate(>>>, bender_ushr_mcall, uint32_t, bender_checkuintrange, "32-bit unsigned integers", bender_ushr32(x1, CS));

    VM_OP(JOP_SHIFT_RIGHT)
    _vm_bitop(>>, bender_binop_call, int32_t, bender_checkintrange, "32-bit signed integers", bender_shr32(x1, x2));

    VM_OP(JOP_SHIFT_RIGHT_IMMEDIATE)
    _vm_bitop_immediate(>>, bender_mcall, int32_t, bender_checkintrange, "32-bit signed integers", bender_shr32(x1, CS));

    VM_OP(JOP_SHIFT_LEFT)
    _vm_bitop(<<, bender_binop_call, int32_t, bender_checkintrange, "32-bit signed integers", bender_shl32(x1, x2));

    VM_OP(JOP_SHIFT_LEFT_IMMEDIATE)
    _vm_bitop_immediate(<<, bender_mcall, int32_t, bender_checkintrange, "32-bit signed integers", bender_shl32(x1, CS));

    VM_OP(JOP_MOVE_NEAR)
    stack[A] = stack[E];
    vm_pcnext();

    VM_OP(JOP_MOVE_FAR)
    stack[E] = stack[A];
    vm_pcnext();

    VM_OP(JOP_JUMP)
    vm_backedge_poll(DS <= 0);
    vm_profile_edge(1);
    vm_jump_to(DS);
    vm_next();

    VM_OP(JOP_JUMP_IF)
    if (bender_truthy(stack[A])) {
        vm_backedge_poll(ES <= 0);
        vm_profile_edge(1);
        vm_jump_to(ES);
    } else {
        vm_profile_edge(0);
        pc++;
    }
    vm_next();

    VM_OP(JOP_JUMP_IF_NOT)
    if (bender_truthy(stack[A])) {
        vm_profile_edge(0);
        pc++;
    } else {
        vm_backedge_poll(ES <= 0);
        vm_profile_edge(1);
        vm_jump_to(ES);
    }
    vm_next();

    VM_OP(JOP_JUMP_IF_NIL)
    if (bender_checktype(stack[A], BENDER_NIL)) {
        vm_backedge_poll(ES <= 0);
        vm_profile_edge(1);
        vm_jump_to(ES);
    } else {
        vm_profile_edge(0);
        pc++;
    }
    vm_next();

    VM_OP(JOP_JUMP_IF_NOT_NIL)
    if (bender_checktype(stack[A], BENDER_NIL)) {
        vm_profile_edge(0);
        pc++;
    } else {
        vm_backedge_poll(ES <= 0);
        vm_profile_edge(1);
        vm_jump_to(ES);
    }
    vm_next();

    VM_OP(JOP_LESS_THAN)
    vm_compop( <);

    VM_OP(JOP_LESS_THAN_EQUAL)
    vm_compop( <=);

    VM_OP(JOP_LESS_THAN_IMMEDIATE)
    vm_compop_imm( <);

    VM_OP(JOP_GREATER_THAN)
    vm_compop( >);

    VM_OP(JOP_GREATER_THAN_EQUAL)
    vm_compop( >=);

    VM_OP(JOP_GREATER_THAN_IMMEDIATE)
    vm_compop_imm( >);

    VM_OP(JOP_EQUALS)
    stack[A] = bender_wrap_boolean(bender_equals(stack[B], stack[C]));
    vm_pcnext();

    VM_OP(JOP_EQUALS_IMMEDIATE)
    stack[A] = bender_wrap_boolean(bender_checktype(stack[B], BENDER_NUMBER) && (bender_unwrap_number(stack[B]) == (double) CS));
    vm_pcnext();

    VM_OP(JOP_NOT_EQUALS)
    stack[A] = bender_wrap_boolean(!bender_equals(stack[B], stack[C]));
    vm_pcnext();

    VM_OP(JOP_NOT_EQUALS_IMMEDIATE)
    stack[A] = bender_wrap_boolean(!bender_checktype(stack[B], BENDER_NUMBER) || (bender_unwrap_number(stack[B]) != (double) CS));
    vm_pcnext();

    VM_OP(JOP_COMPARE) {
        Bender a = bender_wrap_integer(bender_compare(stack[B], stack[C]));
        stack = fiber->data + fiber->frame;
        stack[A] = a;
    }
    vm_pcnext();

    VM_OP(JOP_NEXT)
    vm_commit();
    {
        Bender temp = bender_next_impl(stack[B], stack[C], 1);
        vm_restore();
        vm_lazy_next(temp); /* AI-authored: vm_lazy.h */
        stack[A] = temp;
    }
    vm_pcnext();

    VM_OP(JOP_LOAD_NIL)
    stack[D] = bender_wrap_nil();
    vm_pcnext();

    VM_OP(JOP_LOAD_TRUE)
    stack[D] = bender_wrap_true();
    vm_pcnext();

    VM_OP(JOP_LOAD_FALSE)
    stack[D] = bender_wrap_false();
    vm_pcnext();

    VM_OP(JOP_LOAD_INTEGER)
    stack[A] = bender_wrap_integer(ES);
    vm_pcnext();

    VM_OP(JOP_LOAD_CONSTANT) {
        int32_t cindex = (int32_t)E;
        vm_assert(cindex < func->def->constants_length, "invalid constant");
        stack[A] = func->def->constants[cindex];
        vm_pcnext();
    }

    VM_OP(JOP_LOAD_SELF)
    stack[D] = bender_wrap_function(func);
    vm_pcnext();

    VM_OP(JOP_LOAD_UPVALUE) {
        int32_t eindex = B;
        int32_t vindex = C;
        BenderFuncEnv *env;
        vm_assert(func->def->environments_length > eindex, "invalid upvalue environment");
        env = func->envs[eindex];
        vm_assert(env->length > vindex, "invalid upvalue index");
        vm_assert(bender_env_valid(env), "invalid upvalue environment");
        if (env->offset > 0) {
            /* On stack */
            stack[A] = env->as.fiber->data[env->offset + vindex];
        } else {
            /* Off stack */
            stack[A] = env->as.values[vindex];
        }
        vm_pcnext();
    }

    VM_OP(JOP_SET_UPVALUE) {
        int32_t eindex = B;
        int32_t vindex = C;
        BenderFuncEnv *env;
        vm_assert(func->def->environments_length > eindex, "invalid upvalue environment");
        env = func->envs[eindex];
        vm_assert(env->length > vindex, "invalid upvalue index");
        vm_assert(bender_env_valid(env), "invalid upvalue environment");
        if (env->offset > 0) {
            env->as.fiber->data[env->offset + vindex] = stack[A];
        } else {
            env->as.values[vindex] = stack[A];
            /* G1 Step 5 (design 2.3 item 4): a detached environment is an
             * ordinary heap holder and can be old. */
#ifndef BENDER_GEN_TEST_DROP_UPVALUE
            if (BENDER_GC_NO_ARRAY_IMMEDIATE_ELIDE || !bender_gc_value_immediate(stack[A])) {
                vm_commit(); /* the strict-export rule may panic */
                bender_gc_barrier_object((BenderGCObject *) env, stack[A]);
            }
#endif
        }
        vm_pcnext();
    }

    VM_OP(JOP_CLOSURE) {
        BenderFuncDef *fd;
        BenderFunction *fn;
        int32_t elen;
        int32_t defindex = (int32_t)E;
        vm_assert(defindex < func->def->defs_length, "invalid funcdef");
        fd = func->def->defs[defindex];
        elen = fd->environments_length;
        fn = bender_gcalloc(BENDER_MEMORY_FUNCTION, sizeof(BenderFunction) + ((size_t) elen * sizeof(BenderFuncEnv *)));
        fn->def = fd;
        {
            int32_t i;
            for (i = 0; i < elen; ++i) {
                int32_t inherit = fd->environments[i];
                /* AI-authored: unsigned compare also sends any other negative
                 * index to the current frame instead of reading envs OOB. */
                if ((uint32_t) inherit >= (uint32_t) func->def->environments_length) {
                    BenderStackFrame *frame = bender_stack_frame(stack);
                    if (!frame->env) {
                        /* Lazy capture of current stack frame */
                        BenderFuncEnv *env = bender_gcalloc(BENDER_MEMORY_FUNCENV, sizeof(BenderFuncEnv));
                        env->offset = fiber->frame;
                        env->as.fiber = fiber;
                        env->length = func->def->slotcount;
                        frame->env = env;
                    }
                    fn->envs[i] = frame->env;
                } else {
                    fn->envs[i] = func->envs[inherit];
                }
            }
        }
        stack[A] = bender_wrap_function(fn);
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_PUSH)
    bender_fiber_push(fiber, stack[D]);
    stack = fiber->data + fiber->frame;
    vm_checkgc_pcnext();

    VM_OP(JOP_PUSH_2)
    bender_fiber_push2(fiber, stack[A], stack[E]);
    stack = fiber->data + fiber->frame;
    BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 0, 0);
    maybe_collect();
    BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 0, 1);
    vm_pcnext();

    VM_OP(JOP_PUSH_3)
    bender_fiber_push3(fiber, stack[A], stack[B], stack[C]);
    stack = fiber->data + fiber->frame;
    vm_checkgc_pcnext();

    VM_OP(JOP_PUSH_ARRAY) {
        const Bender *vals;
        int32_t len;
        if (bender_indexed_view(stack[D], &vals, &len)) {
            bender_fiber_pushn(fiber, vals, len);
        } else {
            bender_panicf("expected %T, got %v", BENDER_TFLAG_INDEXED, stack[D]);
        }
    }
    stack = fiber->data + fiber->frame;
    vm_checkgc_pcnext();

    VM_OP(JOP_CALL) {
        vm_maybe_overflow();
        vm_maybe_auto_suspend(1);
        Bender callee = stack[E];
        BENDER_VM_SUPEROP_CALL_ENTRY(callee) /* AI-authored: superop fallback */
        if (fiber->stacktop > fiber->maxstack) {
            vm_throw("stack overflow");
        }
        if (bender_checktype(callee, BENDER_KEYWORD)) {
            vm_commit();
            callee = resolve_method(callee, fiber);
            stack = fiber->data + fiber->frame;
        }
        if (bender_checktype(callee, BENDER_FUNCTION)) {
            BenderFunction *callee_func = bender_unwrap_function(callee);
            /* FFI alias shim fast path (bender_ffi_alias_install): the
             * installed body is exactly `push args; ldc wrapper; tcall`,
             * so calling the wrapper directly is the same call minus the
             * intermediate frame and tailcall. Only the exact installed
             * shape carries the runtime-only flag; arity mismatches,
             * traced runs and profiled runs fall through to the ordinary
             * path. The generated wrapper never mutates argv, so passing
             * the caller's argument slots is equivalent to the shim's
             * pushes. */
            if (callee_func->def->flags & BENDER_FUNCDEF_FLAG_FFI_ALIAS) {
              /* AI-authored: a multi-arity dispatcher carries this
               * runtime-only marker too (fn_multi.c); it never has the
               * alias shape below. Swap in its clause so the ordinary path
               * pushes the clause's frame directly. No usable entry: keep
               * the dispatcher; its funcframe fails below and
               * bender_multi_frame raises the arity error. */
              if (bender_multi_def_p(callee_func->def)) {
                Bender clause = bender_multi_entry(callee_func->def, fiber->stacktop - fiber->stackstart);
                /* A traced dispatcher is traced here, as JOP_TAILCALL and
                 * bender_call trace it before entering the clause. */
                if (callee_func->gc.flags & BENDER_FUNCFLAG_TRACE)
                    vm_do_trace(callee_func, fiber->stacktop - fiber->stackstart, fiber->data + fiber->stackstart);
                if (bender_checktype(clause, BENDER_FUNCTION)) callee_func = bender_unwrap_function(clause);
              } else if ((NULL == bender_vm.profile_table) &&
                    !(callee_func->gc.flags & BENDER_FUNCFLAG_TRACE) &&
                    ((fiber->stacktop - fiber->stackstart) == callee_func->def->arity) &&
                    (callee_func->def->constants_length == 1) &&
                    bender_checktype(callee_func->def->constants[0], BENDER_CFUNCTION)) {
                BenderCFunction alias_cfun = bender_unwrap_cfunction(callee_func->def->constants[0]);
                int32_t alias_argc = fiber->stacktop - fiber->stackstart;
                vm_commit();
                bender_fiber_cframe(fiber, alias_cfun);
                Bender ret = alias_cfun(alias_argc, fiber->data + fiber->frame);
                bender_fiber_popframe(fiber);
                /* `func` still names the CALLER here; the ordinary
                 * function path is what rebinds it to the callee. */
                stack = fiber->data + fiber->frame;
                stack[A] = ret;
                vm_checkgc_pcnext();
              }
            }
            /* Caller identity for the :calledges attribution, captured
             * BEFORE `func` is rebound to the callee. `pc` still points at
             * this call word and is not moved by the frame push below, so
             * the slot index stays the caller's call PC. */
            BenderFunction *calledge_caller = func;
            int32_t calledge_pc = (int32_t)(pc - func->def->bytecode);
            func = callee_func;
            /* Counter-identity half: every Bender-function call the
             * interpreter dispatches here. bender_vm.native_continuations
             * counts the ones a native executor took instead, and the sum
             * must not change when continuation is enabled or disabled. */
            bender_vm.native_interp_calls++;
            if (func->gc.flags & BENDER_FUNCFLAG_TRACE) {
                vm_do_trace(func, fiber->stacktop - fiber->stackstart, fiber->data + fiber->stackstart);
            }
            vm_commit();
            {
                int32_t callargc = fiber->stacktop - fiber->stackstart;
                if (bender_fiber_funcframe(fiber, func)) {
                    /* AI-authored: a multi-arity dispatcher (fn_multi.c). */
                    BenderFunction *clause = bender_multi_frame(fiber, func, 0);
                    if (NULL == clause) {
                        int32_t n = fiber->stacktop - fiber->stackstart;
                        bender_panicf("%v called with %d argument%s, expected %d",
                                     callee, n, n == 1 ? "" : "s", func->def->arity);
                    }
                    func = clause;
                }
                /* UAF fix (Phase 4A): capture argv AFTER the frame push.
                 * bender_fiber_funcframe may realloc fiber->data (capacity
                 * growth), so a pointer captured before it dangles; the
                 * args live at fiber->data + fiber->frame afterwards.
                 * For vararg defs the trailing spread args are consolidated
                 * into one tuple at index def->arity, so sample arity+1. */
                if (NULL != bender_vm.profile_table) {
                    bender_profile_call(func, fiber->data + fiber->frame,
                                       (func->def->flags & BENDER_FUNCDEF_FLAG_VARARG)
                                       ? func->def->arity + 1
                                       : callargc);
                    bender_profile_calledge(calledge_caller, calledge_pc, func, 0);
                }
            }
            stack = fiber->data + fiber->frame;
            pc = func->def->bytecode;
            BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 1, 0);
            maybe_collect();
            BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 1, 1);
            vm_attach_next();
        } else if (bender_checktype(callee, BENDER_CFUNCTION)) {
            vm_commit();
            int32_t argc = fiber->stacktop - fiber->stackstart;
            bender_fiber_cframe(fiber, bender_unwrap_cfunction(callee));
            bender_fiber_frame(fiber)->flags = BENDER_STACKFRAME_REDIRECT_OK;
            Bender ret = bender_unwrap_cfunction(callee)(argc, fiber->data + fiber->frame);
            int32_t redirected = bender_fiber_frame(fiber)->flags & BENDER_STACKFRAME_REDIRECTED;
            bender_fiber_popframe(fiber);
            if (BENDER_UNLIKELY(redirected)) {
                /* AI-authored (native_redirect.h): the wrapper handed this
                 * call to its boxed original. Its arguments are still in
                 * place above the caller's frame; call the original here. */
                fiber->stacktop = fiber->stackstart + argc;
                int rk = vm_redirect_call(fiber, &ret, func, pc, 0);
                if (rk == VM_REDIRECT_ENTERED) {
                    func = bender_unwrap_function(ret);
                    stack = fiber->data + fiber->frame;
                    pc = func->def->bytecode;
                    BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 1, 0);
                    maybe_collect();
                    BENDER_NATIVE_PRIVATE_GATE_HOOK(fiber, 1, 1);
                    vm_attach_next();
                }
                stack = fiber->data + fiber->frame;
                stack[A] = ret;
                if (rk == VM_REDIRECT_VALUE_NOGC) {
                    vm_pcnext();
                }
                vm_checkgc_pcnext();
            }
            stack = fiber->data + fiber->frame;
            stack[A] = ret;
            vm_checkgc_pcnext();
        } else {
            /* AI-authored (S0.5): a container called as a function --
             * (record :key), (array i) -- is a collection read. Record its
             * type at this call PC exactly like JOP_GET/JOP_IN do, before
             * the read can raise or run a method. Profiling-only (the
             * macro tests profile_table), allocation-free. */
            vm_profile_receiver(callee);
            vm_commit();
            Bender ret = call_nonfn(fiber, callee);
            stack = fiber->data + fiber->frame;
            stack[A] = ret;
            vm_pcnext();
        }
    }

    /* AI-authored (bytecode increment 2): see src/core/vm_superops.h. */
    BENDER_VM_SUPEROPS()

    VM_OP(JOP_TAILCALL) {
        vm_maybe_overflow();
        vm_maybe_auto_suspend(1);
        Bender callee = stack[D];
        if (fiber->stacktop > fiber->maxstack) {
            vm_throw("stack overflow");
        }
        if (bender_checktype(callee, BENDER_KEYWORD)) {
            vm_commit();
            callee = resolve_method(callee, fiber);
            stack = fiber->data + fiber->frame;
        }
        if (bender_checktype(callee, BENDER_FUNCTION)) {
            func = bender_unwrap_function(callee);
            if (func->gc.flags & BENDER_FUNCFLAG_TRACE) {
                vm_do_trace(func, fiber->stacktop - fiber->stackstart, fiber->data + fiber->stackstart);
            }
            {
                int32_t callargc = fiber->stacktop - fiber->stackstart;
                if (bender_fiber_funcframe_tail(fiber, func)) {
                    bender_stack_frame(fiber->data + fiber->frame)->pc = pc;
                    /* AI-authored: a multi-arity dispatcher (fn_multi.c). */
                    BenderFunction *clause = bender_multi_frame(fiber, func, 1);
                    if (NULL == clause) {
                        int32_t n = fiber->stacktop - fiber->stackstart;
                        bender_panicf("%v called with %d argument%s, expected %d",
                                     callee, n, n == 1 ? "" : "s", func->def->arity);
                    }
                    func = clause;
                }
                /* UAF fix (Phase 4A): same as JOP_CALL — funcframe_tail
                 * reallocs fiber->data on growth and additionally MEMMOVES
                 * the args down to fiber->data + fiber->frame, so both the
                 * old pointer and the old stackstart location are invalid. */
                if (NULL != bender_vm.profile_table)
                    bender_profile_call(func, fiber->data + fiber->frame,
                                       (func->def->flags & BENDER_FUNCDEF_FLAG_VARARG)
                                       ? func->def->arity + 1
                                       : callargc);
            }
            stack = fiber->data + fiber->frame;
            pc = func->def->bytecode;
            maybe_collect(); vm_attach_next();
        } else {
            Bender retreg;
            int entrance_frame = bender_stack_frame(stack)->flags & BENDER_STACKFRAME_ENTRANCE;
            vm_commit();
            if (bender_checktype(callee, BENDER_CFUNCTION)) {
                int32_t argc = fiber->stacktop - fiber->stackstart;
                bender_fiber_cframe(fiber, bender_unwrap_cfunction(callee));
                bender_fiber_frame(fiber)->flags = BENDER_STACKFRAME_REDIRECT_OK;
                retreg = bender_unwrap_cfunction(callee)(argc, fiber->data + fiber->frame);
                int32_t redirected = bender_fiber_frame(fiber)->flags & BENDER_STACKFRAME_REDIRECTED;
                bender_fiber_popframe(fiber);
                if (BENDER_UNLIKELY(redirected)) {
                    /* AI-authored (native_redirect.h): tail-call the boxed
                     * original in place of the wrapper. */
                    fiber->stacktop = fiber->stackstart + argc;
                    if (vm_redirect_call(fiber, &retreg, func, pc, 1) == VM_REDIRECT_ENTERED) {
                        func = bender_unwrap_function(retreg);
                        stack = fiber->data + fiber->frame;
                        pc = func->def->bytecode;
                        maybe_collect(); vm_attach_next();
                    }
                }
            } else {
                /* AI-authored (S0.5): tail-position container read; same
                 * receiver evidence as the JOP_CALL path above. */
                vm_profile_receiver(callee);
                retreg = call_nonfn(fiber, callee);
            }
            bender_fiber_popframe(fiber);
            if (entrance_frame) {
                vm_return_no_restore(BENDER_SIGNAL_OK, retreg);
            }
            vm_restore();
            stack[A] = retreg;
            maybe_collect(); vm_attach_pcnext();
        }
    }

    VM_OP(JOP_RESUME) {
        Bender retreg;
        vm_maybe_overflow();
        vm_maybe_auto_suspend(1);
        vm_assert_type(stack[B], BENDER_FIBER);
        BenderFiber *child = bender_unwrap_fiber(stack[B]);
        if (bender_check_can_resume(child, &retreg, 0)) {
            vm_commit();
            bender_panicv(retreg);
        }
        fiber->child = child;
        BenderSignal sig = bender_continue_no_check(child, stack[C], &retreg);
        stack = fiber->data + fiber->frame;
        if (sig != BENDER_SIGNAL_OK && !(child->flags & (1 << sig))) {
            /* P3.6: nested child suspended (not completed): parking
             * here would strand live C frames for others to clobber
             * if any parked party is shared. Fail loud instead
             * (nested-complete flows through untouched). */
            if ((sig == BENDER_SIGNAL_EVENT || sig == BENDER_SIGNAL_YIELD ||
                    sig == BENDER_SIGNAL_INTERRUPT) &&
                    bender_fiber_chain_has_shared(fiber)) {
                vm_throw("nested fiber suspended under a shared-stack "
                         "ancestor (await outside protect, or use private "
                         "fibers for coroutines)");
            }
            vm_return(sig, retreg);
        }
        fiber->child = NULL;
        stack[A] = retreg;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_SIGNAL) {
        int32_t s = C;
        /* AI-authored: USER8/USER9 are the scheduler's INTERRUPT/EVENT. */
        if (s > BENDER_SIGNAL_USER7) vm_throw("sig immediate above user7");
        vm_return(s, stack[B]);
    }

    VM_OP(JOP_PROPAGATE) {
        Bender fv = stack[C];
        vm_assert_type(fv, BENDER_FIBER);
        BenderFiber *f = bender_unwrap_fiber(fv);
        BenderFiberStatus sub_status = bender_fiber_status(f);
        if (sub_status > BENDER_STATUS_USER9) {
            vm_commit();
            bender_panicf("cannot propagate from fiber with status :%s",
                         bender_status_names[sub_status]);
        }
        fiber->child = f;
        vm_return((int) sub_status, stack[B]);
    }

    VM_OP(JOP_CANCEL) {
        Bender retreg;
        vm_assert_type(stack[B], BENDER_FIBER);
        BenderFiber *child = bender_unwrap_fiber(stack[B]);
        if (bender_check_can_resume(child, &retreg, 1)) {
            vm_commit();
            bender_panicv(retreg);
        }
        fiber->child = child;
        BenderSignal sig = bender_continue_signal(child, stack[C], &retreg, BENDER_SIGNAL_ERROR);
        if (sig != BENDER_SIGNAL_OK && !(child->flags & (1 << sig))) {
            /* P3.6: same nested-suspend hazard as JOP_RESUME (a
             * cancelled child may catch and keep running). */
            if ((sig == BENDER_SIGNAL_EVENT || sig == BENDER_SIGNAL_YIELD ||
                    sig == BENDER_SIGNAL_INTERRUPT) &&
                    bender_fiber_chain_has_shared(fiber)) {
                vm_throw("nested fiber suspended under a shared-stack "
                         "ancestor (await outside protect, or use private "
                         "fibers for coroutines)");
            }
            vm_return(sig, retreg);
        }
        fiber->child = NULL;
        stack = fiber->data + fiber->frame;
        stack[A] = retreg;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_PUT)
    vm_abstract_write(stack[A], stack[B], stack[C]);
    vm_commit();
    fiber->flags |= BENDER_FIBER_RESUME_NO_USEVAL;
    bender_put(stack[A], stack[B], stack[C]);
    stack = fiber->data + fiber->frame;
    fiber->flags &= ~BENDER_FIBER_RESUME_NO_USEVAL;
    vm_checkgc_pcnext();

    VM_OP(JOP_PUT_INDEX)
    vm_tvec_write(stack[A], bender_wrap_integer(C), stack[B]);
    vm_commit();
    fiber->flags |= BENDER_FIBER_RESUME_NO_USEVAL;
    bender_putindex(stack[A], C, stack[B]);
    stack = fiber->data + fiber->frame;
    fiber->flags &= ~BENDER_FIBER_RESUME_NO_USEVAL;
    vm_checkgc_pcnext();

    /* AI-authored: shared lazy-seq/pull entry (vm_lazy.h); reached only by goto. */
    VM_LAZY_ENTER

    VM_OP(JOP_IN)
    vm_profile_receiver(stack[B]);
    vm_abstract_read(stack[B], stack[C], stack[A]);
    vm_lazy_read(stack[B], stack[C], BENDER_LAZY_IN);
    vm_commit();
    {
        Bender a = bender_in(stack[B], stack[C]);
        stack = fiber->data + fiber->frame;
        stack[A] = a;
    }
    vm_pcnext();

    /* Fused (in ds <const small int>): key comes from the UNSIGNED
     * immediate rather than a preceding load_integer into a slot.
     * Calls bender_in -- the SAME entry point as JOP_IN above -- so
     * behavior is identical in every case, including the raise on an
     * out-of-range string/symbol/keyword index where bender_getindex
     * (and therefore JOP_GET_INDEX) would instead yield nil. */
    VM_OP(JOP_IN_IMMEDIATE)
    vm_profile_receiver(stack[B]);
    vm_tvec_read(stack[B], bender_wrap_integer((int32_t)(uint8_t) C), stack[A]);
    vm_lazy_read(stack[B], bender_wrap_integer((int32_t)(uint8_t) C), BENDER_LAZY_IN);
    vm_commit();
    {
        Bender a = bender_in(stack[B], bender_wrap_integer((int32_t)(uint8_t) C));
        stack = fiber->data + fiber->frame;
        stack[A] = a;
    }
    vm_pcnext();

    VM_OP(JOP_GET)
    vm_profile_receiver(stack[B]);
    vm_abstract_read(stack[B], stack[C], stack[A]);
    vm_lazy_read(stack[B], stack[C], BENDER_LAZY_GET);
    vm_commit();
    {
        Bender a = bender_get(stack[B], stack[C]);
        stack = fiber->data + fiber->frame;
        stack[A] = a;
    }
    vm_pcnext();

    VM_OP(JOP_GET_INDEX)
    vm_profile_receiver(stack[B]);
    vm_tvec_read(stack[B], bender_wrap_integer(C), stack[A]);
    vm_lazy_read(stack[B], bender_wrap_integer(C), BENDER_LAZY_GET);
    vm_commit();
    {
        Bender a = bender_getindex(stack[B], C);
        stack = fiber->data + fiber->frame;
        stack[A] = a;
    }
    vm_pcnext();

    VM_OP(JOP_IS_LAZY_SEQ)
    stack[A] = bender_wrap_boolean(bender_checktype(stack[E], BENDER_ABSTRACT) &&
                                  bender_abstract_type(bender_unwrap_abstract(stack[E])) == &bender_lazyseq_type);
    vm_pcnext();

    VM_OP(JOP_LENGTH)
    vm_tvec_len(stack[E], stack[A]);
    vm_commit();
    {
        Bender a = bender_lengthv(stack[E]);
        stack = fiber->data + fiber->frame;
        stack[A] = a;
    }
    vm_pcnext();

    VM_OP(JOP_MAKE_ARRAY) {
        int32_t count = fiber->stacktop - fiber->stackstart;
        Bender *mem = fiber->data + fiber->stackstart;
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
        if (count == 8 && bender_vm.array_inline8) {
            stack[D] = bender_wrap_array(bender_array_vm8(mem));
        } else
#endif
        {
            stack[D] = bender_wrap_array(bender_array_n(mem, count));
        }
        fiber->stacktop = fiber->stackstart;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_MAKE_TUPLE)
    /* fallthrough */
    VM_OP(JOP_MAKE_BRACKET_TUPLE) {
        int32_t count = fiber->stacktop - fiber->stackstart;
        Bender *mem = fiber->data + fiber->stackstart;
        const Bender *tup = bender_tuple_n(mem, count);
        if (opcode == JOP_MAKE_BRACKET_TUPLE)
            bender_tuple_flag(tup) |= BENDER_TUPLE_FLAG_BRACKETCTOR;
        stack[D] = bender_wrap_tuple(tup);
        fiber->stacktop = fiber->stackstart;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_MAKE_SCRATCH_TUPLE) {
        int32_t count = fiber->stacktop - fiber->stackstart;
        Bender *mem = fiber->data + fiber->stackstart;
        Bender scratch = stack[E];
        BenderArray *arr;
        if (bender_checktype(scratch, BENDER_ARRAY)) {
            arr = bender_unwrap_array(scratch);
            if (arr->capacity < count)
                bender_array_ensure(arr, count, 1);
            if (count) {
                memcpy(arr->data, mem, sizeof(Bender) * (size_t) count);
                /* G1 Step 5 (design 2.3 item 1): the frame-slot array can
                 * be old; one container-level record covers the window. */
#ifndef BENDER_GEN_TEST_DROP_SCRATCH
                bender_gc_gen_barrier_container(&arr->gc);
#endif
            }
            arr->count = count;
        } else {
            arr = bender_array_n(mem, count);
            scratch = bender_wrap_array(arr);
            stack[E] = scratch;
        }
        stack[A] = scratch;
        fiber->stacktop = fiber->stackstart;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_MAKE_TABLE) {
        int32_t count = fiber->stacktop - fiber->stackstart;
        Bender *mem = fiber->data + fiber->stackstart;
        if (count & 1) {
            vm_commit();
            bender_panicf("expected even number of arguments to table constructor, got %d", count);
        }
        BenderTable *table = bender_table(count / 2);
        for (int32_t i = 0; i < count; i += 2)
            bender_table_put(table, mem[i], mem[i + 1]);
        stack[D] = bender_wrap_table(table);
        fiber->stacktop = fiber->stackstart;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_MAKE_STRUCT) {
        int32_t count = fiber->stacktop - fiber->stackstart;
        Bender *mem = fiber->data + fiber->stackstart;
        if (count & 1) {
            vm_commit();
            bender_panicf("expected even number of arguments to struct constructor, got %d", count);
        }
        BenderKV *st = bender_struct_begin(count / 2);
        for (int32_t i = 0; i < count; i += 2)
            bender_struct_put(st, mem[i], mem[i + 1]);
        stack[D] = bender_wrap_struct(bender_struct_end(st));
        fiber->stacktop = fiber->stackstart;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_MAKE_STRING) {
        int32_t count = fiber->stacktop - fiber->stackstart;
        Bender *mem = fiber->data + fiber->stackstart;
        BenderBuffer buffer;
        bender_buffer_init(&buffer, 10 * count);
        for (int32_t i = 0; i < count; i++)
            bender_to_string_b(&buffer, mem[i]);
        stack[D] = bender_stringv(buffer.data, buffer.count);
        bender_buffer_deinit(&buffer);
        fiber->stacktop = fiber->stackstart;
        vm_checkgc_pcnext();
    }

    VM_OP(JOP_MAKE_BUFFER) {
        int32_t count = fiber->stacktop - fiber->stackstart;
        Bender *mem = fiber->data + fiber->stackstart;
        BenderBuffer *buffer = bender_buffer(10 * count);
        for (int32_t i = 0; i < count; i++)
            bender_to_string_b(buffer, mem[i]);
        stack[D] = bender_wrap_buffer(buffer);
        fiber->stacktop = fiber->stackstart;
        vm_checkgc_pcnext();
    }

    VM_END()
}

/* AI-authored (native_redirect.h): the Tier-A deopt redirect, taken when the
 * cfunction a JOP_CALL (tail = 0) or JOP_TAILCALL (tail = 1) just called
 * marked its C frame REDIRECTED. The caller has popped that C frame and
 * restored stacktop over the call's arguments; *io holds the callee the
 * wrapper handed back. This repeats exactly what the opcode does for that
 * callee: a Bender function gets its frame pushed here (with the opcode's
 * trace, arity error, profiling and call counter) and VM_REDIRECT_ENTERED
 * tells run_vm to enter it; anything else is called here and its value is
 * returned in *io. `caller` and `pc` are run_vm's func and pc at the call,
 * already committed to the caller's frame. Cold and out of line so run_vm's
 * hot call path does not pay for it. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((cold, noinline))
#elif defined(_MSC_VER)
__declspec(noinline)
#endif
static int vm_redirect_call(BenderFiber *fiber, Bender *io, BenderFunction *caller,
                            uint32_t *pc, int tail) {
    Bender callee = *io;
    for (;;) {
        if (bender_checktype(callee, BENDER_FUNCTION)) {
            BenderFunction *callee_func = bender_unwrap_function(callee);
            int32_t callargc = fiber->stacktop - fiber->stackstart;
            if (!tail) {
                /* JOP_CALL's FFI alias shim fast path, same conditions. */
                if ((callee_func->def->flags & BENDER_FUNCDEF_FLAG_FFI_ALIAS) &&
                        (NULL == bender_vm.profile_table) &&
                        !(callee_func->gc.flags & BENDER_FUNCFLAG_TRACE) &&
                        (callargc == callee_func->def->arity) &&
                        (callee_func->def->constants_length == 1) &&
                        bender_checktype(callee_func->def->constants[0], BENDER_CFUNCTION)) {
                    BenderCFunction alias_cfun = bender_unwrap_cfunction(callee_func->def->constants[0]);
                    bender_fiber_cframe(fiber, alias_cfun);
                    *io = alias_cfun(callargc, fiber->data + fiber->frame);
                    bender_fiber_popframe(fiber);
                    return VM_REDIRECT_VALUE;
                }
                bender_vm.native_interp_calls++;
            }
            if (callee_func->gc.flags & BENDER_FUNCFLAG_TRACE) {
                vm_do_trace(callee_func, fiber->stacktop - fiber->stackstart, fiber->data + fiber->stackstart);
            }
            if (tail ? bender_fiber_funcframe_tail(fiber, callee_func)
                    : bender_fiber_funcframe(fiber, callee_func)) {
                if (tail) bender_stack_frame(fiber->data + fiber->frame)->pc = pc;
                BenderFunction *clause = bender_multi_frame(fiber, callee_func, tail); /* AI-authored */
                if (NULL == clause) {
                    int32_t n = fiber->stacktop - fiber->stackstart;
                    bender_panicf("%v called with %d argument%s, expected %d",
                                 callee, n, n == 1 ? "" : "s", callee_func->def->arity);
                }
                callee_func = clause;
            }
            if (NULL != bender_vm.profile_table) {
                bender_profile_call(callee_func, fiber->data + fiber->frame,
                                   (callee_func->def->flags & BENDER_FUNCDEF_FLAG_VARARG)
                                   ? callee_func->def->arity + 1
                                   : callargc);
                if (!tail) {
                    bender_profile_calledge(caller, (int32_t)(pc - caller->def->bytecode), callee_func, 0);
                }
            }
            *io = bender_wrap_function(callee_func); /* the clause, for a multi-arity callee */
            return VM_REDIRECT_ENTERED;
        }
        if (bender_checktype(callee, BENDER_CFUNCTION)) {
            int32_t argc = fiber->stacktop - fiber->stackstart;
            bender_fiber_cframe(fiber, bender_unwrap_cfunction(callee));
            bender_fiber_frame(fiber)->flags = BENDER_STACKFRAME_REDIRECT_OK;
            Bender ret = bender_unwrap_cfunction(callee)(argc, fiber->data + fiber->frame);
            int32_t redirected = bender_fiber_frame(fiber)->flags & BENDER_STACKFRAME_REDIRECTED;
            bender_fiber_popframe(fiber);
            if (redirected) {
                fiber->stacktop = fiber->stackstart + argc;
                callee = ret;
                continue;
            }
            *io = ret;
            return VM_REDIRECT_VALUE;
        }
        /* Containers and other callables: the opcode's call_nonfn path. */
        {
            BenderFunction *func = caller;
            vm_profile_receiver(callee);
        }
        *io = call_nonfn(fiber, callee);
        return tail ? VM_REDIRECT_VALUE : VM_REDIRECT_VALUE_NOGC;
    }
}

/*
 * Execute a single instruction in the fiber. Does this by inspecting
 * the fiber, setting a breakpoint at the next instruction, executing, and
 * resetting breakpoints to how they were prior. Yes, it's a bit hacky.
 */
BenderSignal bender_step(BenderFiber *fiber, Bender in, Bender *out) {
    /* No finished or currently alive fibers. */
    BenderFiberStatus status = bender_fiber_status(fiber);
    if (status == BENDER_STATUS_ALIVE ||
            status == BENDER_STATUS_DEAD ||
            status == BENDER_STATUS_ERROR) {
        bender_panicf("cannot step fiber with status :%s", bender_status_names[status]);
    }

    /* Get PC for setting breakpoints */
    uint32_t *pc = bender_stack_frame(fiber->data + fiber->frame)->pc;

    /* Check current opcode (sans debug flag). This tells us where the next or next two candidate
     * instructions will be. Usually it's the next instruction in memory,
     * but for branching instructions it is also the target of the branch. */
    uint32_t *nexta = NULL, *nextb = NULL, olda = 0, oldb = 0;

    /* Set temporary breakpoints */
    switch (*pc & 0x7F) {
        default:
            nexta = pc + 1;
            break;
        /* These we just ignore for now. Supporting them means
         * we could step into and out of functions (including JOP_CALL). */
        case JOP_RETURN_NIL:
        case JOP_RETURN:
        case JOP_ERROR:
        case JOP_TAILCALL:
            break;
        case JOP_JUMP:
            nexta = pc + DS;
            break;
        case JOP_JUMP_IF:
        case JOP_JUMP_IF_NOT:
        case JOP_JUMP_IF_NIL:
        case JOP_JUMP_IF_NOT_NIL:
            nexta = pc + 1;
            nextb = pc + ES;
            break;
    }
    /* A branch to its fallthrough still has just one bytecode word to save. */
    if (nextb == nexta) nextb = NULL;
    if (nexta) {
        olda = *nexta;
        *nexta |= 0x80;
    }
    if (nextb) {
        oldb = *nextb;
        *nextb |= 0x80;
    }

    /* Go */
#ifdef BENDER_NATIVE_EXECUTORS
    bender_vm.native_stepping++;
    bender_native_gate_refresh();
#elif defined(BJ_NOT_STEPPING)
    vm_jit_step_depth++;
#endif
    BenderSignal signal = bender_continue(fiber, in, out);
#ifdef BENDER_NATIVE_EXECUTORS
    /* Saturating: a bender_init on this thread during the step resets the
     * count, and the gate must not stay closed by a negative count. */
    if (bender_vm.native_stepping > 0) bender_vm.native_stepping--;
    bender_native_gate_refresh();
#elif defined(BJ_NOT_STEPPING)
    vm_jit_step_depth--;
#endif

    /* Restore */
    if (nexta) *nexta = olda;
    if (nextb) *nextb = oldb;

    return signal;
}

static Bender void_cfunction(int32_t argc, Bender *argv) {
    (void) argc;
    (void) argv;
    bender_panic("placeholder");
}

Bender bender_call(BenderFunction *fun, int32_t argc, const Bender *argv) {
#ifdef BENDER_NATIVE_V2_TEST
    bender_native_v2_test_effect();
#endif
    /* Check entry conditions */
    if (!bender_vm.fiber)
        bender_panic("bender_call failed because there is no current fiber");
    if (bender_vm.stackn >= BENDER_RECURSION_GUARD)
        bender_panic("C stack recursed too deeply");
    /* Phase D3: C-driven nesting deepens the native stack; convert a
     * pending fault-handler overflow the same way JOP_CALL does. */
    if (bender_vm.fiber->stack_overflowed) {
        bender_vm.fiber->stack_overflowed = 0;
        bender_panic("fiber native stack overflow");
    }

    /* Dirty stack */
    int32_t dirty_stack = bender_vm.fiber->stacktop - bender_vm.fiber->stackstart;
    if (dirty_stack) {
        bender_fiber_cframe(bender_vm.fiber, void_cfunction);
    }

    /* Tracing */
    if (fun->gc.flags & BENDER_FUNCFLAG_TRACE) {
        bender_vm.stackn++;
        vm_do_trace(fun, argc, argv);
        bender_vm.stackn--;
    }

    /* Push frame */
    bender_fiber_pushn(bender_vm.fiber, argv, argc);
    if (bender_fiber_funcframe(bender_vm.fiber, fun) &&
            NULL == bender_multi_frame(bender_vm.fiber, fun, 0)) { /* AI-authored */
        int32_t min = fun->def->min_arity;
        int32_t max = fun->def->max_arity;
        Bender funv = bender_wrap_function(fun);
        if (min == max && min != argc)
            bender_panicf("arity mismatch in %v, expected %d, got %d", funv, min, argc);
        if (min >= 0 && argc < min)
            bender_panicf("arity mismatch in %v, expected at least %d, got %d", funv, min, argc);
        bender_panicf("arity mismatch in %v, expected at most %d, got %d", funv, max, argc);
    }
    bender_fiber_frame(bender_vm.fiber)->flags |= BENDER_STACKFRAME_ENTRANCE;

    /* Set up */
    int32_t oldn = bender_vm.stackn++;
    int handle = bender_gclock();

    /* Run vm */
    bender_vm.fiber->flags |= BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP;
    int old_coerce_error = bender_vm.coerce_error;
    bender_vm.coerce_error = 1;
    BenderSignal signal = run_vm(bender_vm.fiber, bender_wrap_nil());
    bender_vm.coerce_error = old_coerce_error;

    /* Phase 1.1 (see docs/internals/native-fibers.md): a suspension signal
     * (yield, user signal, debug, ...) reached through these live C frames
     * must freeze the whole C chain with a context switch instead of being
     * coerced to an error. Each resume re-enters the nested VM below, so
     * the yielding function runs to completion and its C callers observe
     * an ordinary call. */
    while (signal != BENDER_SIGNAL_OK && signal != BENDER_SIGNAL_ERROR) {
        BenderFiber *susp_fiber = bender_vm.fiber;
        bender_suspend_swap(susp_fiber, signal, *bender_vm.return_reg);
        /* Resumed. A signal may have been smuggled in (e.g. cancel);
         * consume it the way run_vm entry does. */
        if (susp_fiber->flags & BENDER_FIBER_RESUME_SIGNAL) {
            signal = (susp_fiber->gc.flags & BENDER_FIBER_STATUS_MASK) >> BENDER_FIBER_STATUS_OFFSET;
            susp_fiber->gc.flags &= ~BENDER_FIBER_STATUS_MASK;
            susp_fiber->flags &= ~BENDER_FIBER_RESUME_SIGNAL;
            bender_vm.return_reg[0] = susp_fiber->in_value;
            if (signal == BENDER_SIGNAL_OK) {
                /* Cannot happen via continue_signal, but stay total: an OK
                 * smuggle is a plain resume. */
                continue;
            }
            if (signal != BENDER_SIGNAL_ERROR) {
                /* A new suspension was injected on resume: propagate it
                 * outward the same way. */
                continue;
            }
            break;
        }
        /* Plain resume: deliver the resume value as the yield result and
         * keep running the nested call. Clear any stale re-entry flags so
         * delivery behaves exactly like the trampoline's run_vm re-entry. */
        susp_fiber->flags &= ~(BENDER_FIBER_RESUME_NO_USEVAL | BENDER_FIBER_RESUME_NO_SKIP);
        signal = run_vm(susp_fiber, susp_fiber->in_value);
    }

    /* Teardown */
    bender_vm.stackn = oldn;
    bender_gcunlock(handle);
    if (dirty_stack) {
        bender_fiber_popframe(bender_vm.fiber);
        bender_vm.fiber->stacktop += dirty_stack;
    }

    if (signal != BENDER_SIGNAL_OK) {
        /* Should match logic in bender_signalv */
#ifdef BENDER_EV
        if (bender_vm.root_fiber != NULL && signal == BENDER_SIGNAL_EVENT) {
            bender_vm.root_fiber->sched_id++;
        }
#endif
        if (signal != BENDER_SIGNAL_ERROR) {
            *bender_vm.return_reg = bender_wrap_string(bender_formatc("%v coerced from %s to error", *bender_vm.return_reg, bender_signal_names[signal]));
        }
        bender_panicv(*bender_vm.return_reg);
    }

    return *bender_vm.return_reg;
}

/* P3.6: walk the resume chain for shared-stack fibers parked
 * mid-C (child links verified intact — a stale link means that
 * ancestor already unwound normally and is safe). Self excluded:
 * the suspender abandons cleanly and re-primes on wake. Bounded. */
static int bender_fiber_chain_has_shared(BenderFiber *fiber) {
    int depth = 0;
    BenderFiber *prev = fiber;
    BenderFiber *f = fiber->resume_fiber;
    while (NULL != f && depth < 1024) {
        if (f->child != prev) break;
        if (f->shared_stack) return 1;
        prev = f;
        f = f->resume_fiber;
        depth++;
    }
    return 0;
}

static BenderSignal bender_check_can_resume_full(BenderFiber *fiber, Bender *out, int is_cancel) {
    /* Check conditions */
    BenderFiberStatus old_status = bender_fiber_status(fiber);
    if (bender_vm.stackn >= BENDER_RECURSION_GUARD) {
        bender_fiber_set_status(fiber, BENDER_STATUS_ERROR);
        *out = bender_cstringv("C stack recursed too deeply");
        return BENDER_SIGNAL_ERROR;
    }
    /* If a "task" fiber is trying to be used as a normal fiber, detect that. See bug #920.
     * Fibers must be marked as root fibers manually, or by the ev scheduler. */
    if (bender_vm.fiber != NULL && (fiber->gc.flags & BENDER_FIBER_EV_GCFLAG_ROOT)) {
#ifdef BENDER_EV
        *out = bender_cstringv(is_cancel
                              ? "cannot cancel root fiber, use ev/cancel"
                              : "cannot resume root fiber, use ev/go");
#else
        *out = bender_cstringv(is_cancel
                              ? "cannot cancel root fiber"
                              : "cannot resume root fiber");
#endif
        return BENDER_SIGNAL_ERROR;
    }
    if (old_status == BENDER_STATUS_ALIVE ||
            old_status == BENDER_STATUS_DEAD ||
            (old_status >= BENDER_STATUS_USER0 && old_status <= BENDER_STATUS_USER4) ||
            old_status == BENDER_STATUS_ERROR) {
        const uint8_t *str = bender_formatc("cannot resume fiber with status :%s",
                                           bender_status_names[old_status]);
        *out = bender_wrap_string(str);
        return BENDER_SIGNAL_ERROR;
    }
    return BENDER_SIGNAL_OK;
}

void bender_try_init(BenderTryState *state) {
    NV2_TRY(state, 0);
    state->stackn = bender_vm.stackn++;
    state->gc_handle = bender_vm.gc_suspend;
    state->vm_fiber = bender_vm.fiber;
    state->vm_jmp_buf = bender_vm.signal_buf;
    state->vm_return_reg = bender_vm.return_reg;
    state->coerce_error = bender_vm.coerce_error;
    bender_vm.return_reg = &(state->payload);
    bender_vm.signal_buf = &(state->buf);
    bender_vm.coerce_error = 0;
}

void bender_restore(BenderTryState *state) {
    NV2_TRY(state, 1);
    bender_vm.stackn = state->stackn;
    bender_vm.gc_suspend = state->gc_handle;
    bender_vm.fiber = state->vm_fiber;
    bender_vm.signal_buf = state->vm_jmp_buf;
    bender_vm.return_reg = state->vm_return_reg;
    bender_vm.coerce_error = state->coerce_error;
}

/* Phase 1.1 swap-suspension (see docs/internals/native-fibers.md). The VM * dynamic registers always describe the RUNNING party. When a fiber
 * suspends with live C frames, its registers are parked in the fiber and
 * the resumer's parked registers loaded, so nothing points into the
 * frozen C stack while the resumer runs. bender_continue_no_check does the
 * inverse when resuming. Host (non-fiber) code parks in bender_vm.base_*. */

/* Park the live registers into a fiber (the suspending/yielding party). */
static void bender_vmregs_save(BenderFiber *f) {
    NV2_SWITCH(f, 0);
    f->saved_signal_buf = bender_vm.signal_buf;
    f->saved_return_reg = bender_vm.return_reg;
    f->saved_coerce_error = bender_vm.coerce_error;
    f->saved_stackn = bender_vm.stackn;
    f->saved_gc_suspend = bender_vm.gc_suspend;
}

/* Load parked registers from a fiber (the party being switched to). */
static void bender_vmregs_load(BenderFiber *f) {
    NV2_SWITCH(f, 1);
    bender_vm.signal_buf = f->saved_signal_buf;
    bender_vm.return_reg = f->saved_return_reg;
    bender_vm.coerce_error = f->saved_coerce_error;
    bender_vm.stackn = f->saved_stackn;
    bender_vm.gc_suspend = f->saved_gc_suspend;
}

/* Park the live registers into the host slots. */
static void bender_vmregs_save_base(void) {
    NV2_SWITCH(NULL, 0);
    bender_vm.base_signal_buf = bender_vm.signal_buf;
    bender_vm.base_return_reg = bender_vm.return_reg;
    bender_vm.base_coerce_error = bender_vm.coerce_error;
    bender_vm.base_stackn = bender_vm.stackn;
    bender_vm.base_gc_suspend = bender_vm.gc_suspend;
}

/* Load parked registers from the host slots. */
static void bender_vmregs_load_base(void) {
    NV2_SWITCH(NULL, 1);
    bender_vm.signal_buf = bender_vm.base_signal_buf;
    bender_vm.return_reg = bender_vm.base_return_reg;
    bender_vm.coerce_error = bender_vm.base_coerce_error;
    bender_vm.stackn = bender_vm.base_stackn;
    bender_vm.gc_suspend = bender_vm.base_gc_suspend;
}

/* Suspend the running fiber with live C frames on its native stack.
 * Publishes sig/payload exactly like the trampoline does on a returned
 * signal, parks this fiber's registers, loads the resumer's, and switches
 * out. On resume, execution continues after this call with this fiber's
 * registers live again (re-parked by bender_continue_no_check beforehand). */
static void bender_suspend_swap(BenderFiber *fiber, BenderSignal sig, Bender payload) {
    fiber->out_payload = payload;
    fiber->out_signal = sig;
    fiber->last_value = payload;
    bender_fiber_set_status(fiber, sig);
    /* The previous resume argument has been consumed. A parked fiber
     * receives a fresh input before its C frames run again. */
    fiber->in_value = bender_wrap_nil();
    fiber->suspend_mode = 1;
    bender_vmregs_save(fiber);
    BenderFiber *resumer = fiber->resume_fiber;
    if (resumer) {
        bender_vmregs_load(resumer);
    } else {
        bender_vmregs_load_base();
    }
    bender_vm.fiber = resumer;
    bender_fiber_ctx_swap(&fiber->ctx, fiber->resume_ctx);
}

/* Suspend the current fiber from C with a yield signal (see bender.h).
 * Works from any C code running on the fiber's native stack: cfunctions,
 * nested bender_call frames, or future AOT-compiled frames. */
Bender bender_fiber_yield(Bender v) {
    BenderFiber *fiber = bender_vm.fiber;
    if (NULL == fiber) bender_panic("bender_fiber_yield failed because there is no current fiber");
    if (NULL == fiber->resume_ctx) bender_panic("bender_fiber_yield failed because the fiber was never resumed");
    /* P3.6: raw yield needs its C frames preserved across the switch
     * (resume continues them), which shared stacks cannot do (others
     * clobber the region). Fail loud — coroutines stay private. */
    if (fiber->shared_stack) {
        bender_panic("cannot yield from a shared-stack fiber "
                    "(use private fibers for coroutines)");
    }
    BenderSignal sig = BENDER_SIGNAL_YIELD;
    for (;;) {
        bender_suspend_swap(fiber, sig, v);
        /* Resumed: consume a smuggled signal the way run_vm entry does. */
        if (fiber->flags & BENDER_FIBER_RESUME_SIGNAL) {
            BenderSignal psig = (fiber->gc.flags & BENDER_FIBER_STATUS_MASK) >> BENDER_FIBER_STATUS_OFFSET;
            fiber->gc.flags &= ~BENDER_FIBER_STATUS_MASK;
            fiber->flags &= ~BENDER_FIBER_RESUME_SIGNAL;
            bender_vm.return_reg[0] = fiber->in_value;
            if (psig == BENDER_SIGNAL_ERROR) {
                bender_panicv(fiber->in_value);
            }
            if (psig != BENDER_SIGNAL_OK) {
                /* A new suspension was injected on resume: send the
                 * injected signal outward with the resume value. */
                sig = psig;
                v = fiber->in_value;
                continue;
            }
        }
        return fiber->in_value;
    }
}

/* Per-fiber interpreter loop; see docs/internals/native-fibers.md. This
 * runs on the fiber's own native stack (primed via bender_fiber_ctx_prime).
 * Between resumes of a fiber, we sit at the ctx_swap waiting to be
 * switched in; on each resume, we run one VM entry, publish the result on
 * the fiber, and switch back to the resumer. VM values, signals and
 * longjmp targets never cross fiber boundaries: every signal handler
 * (jmp_buf) and return register lives in this loop's BenderTryState on the
 * fiber's stack. */
BENDER_HOT void bender_fiber_trampoline(void) {
    for (;;) {
        BenderFiber *fiber = bender_vm.fiber;
        BenderSignal sig;
        BenderTryState tstate;
        sig = bender_try(&tstate);
        if (!sig) {
            sig = run_vm(fiber, fiber->in_value);
        }
        bender_restore(&tstate);
        fiber->out_payload = tstate.payload;
        fiber->out_signal = sig;
        fiber->last_value = tstate.payload;
        /* run_vm consumed the previous input; the next resume installs
         * its own value. Do not retain the old input while parked. */
        fiber->in_value = bender_wrap_nil();
        /* The fiber returned to the trampoline (no frozen C stack above
         * this point): resume re-enters run_vm, and any stale swap-suspend
         * mode from an earlier nested suspension is over. */
        fiber->suspend_mode = 0;
        bender_fiber_set_status(fiber, sig);
        /* Hand control back with a full register exchange, mirroring
         * bender_suspend_swap: park this fiber, load the resumer. */
        bender_vmregs_save(fiber);
        BenderFiber *tr_resumer = fiber->resume_fiber;
        if (tr_resumer) {
            bender_vmregs_load(tr_resumer);
        } else {
            bender_vmregs_load_base();
        }
        bender_vm.fiber = tr_resumer;
        bender_fiber_ctx_swap(&fiber->ctx, fiber->resume_ctx);
    }
}

/* Nested-resume quantum charge. Every resume refills the poll budget (see
 * below), including NESTED ones: try / protect / defer / with / with-dyns
 * resume a child fiber inside the running task, as does the parked child
 * chain of a task woken inside one of those. Nothing restored the outer
 * budget afterwards, so a task whose loop goes through a nested resume
 * never exhausted its slice: a runnext ping-pong pair (ev.c
 * bender_schedule_runnext) kept the run-queue head forever and the tail --
 * expired timers, cross-lane deliveries, :lane-stop wakes -- never ran
 * (test/suite-p2-runnext-fair.ben). Now a nested resume still starts its
 * child with a full budget (the child's behaviour is unchanged), but the
 * polls the child spent are charged to the outer budget on return, which is
 * left at >= 1 so an exhausted outer yields at its next poll.
 * bender_resume_depth counts no_check frames whose child is running on this
 * thread. BENDER_QUANTUM_CHARGE_NESTED=0 (read once at init) refills
 * nested resumes as before. */
static BENDER_THREAD_LOCAL int32_t bender_resume_depth = 0;
static volatile int bender_quantum_charge_nested = -1;
static void bender_quantum_charge_init(void) {
    if (bender_quantum_charge_nested < 0) {
        const char *e = getenv("BENDER_QUANTUM_CHARGE_NESTED");
        bender_quantum_charge_nested = (NULL != e && 0 == strcmp(e, "0")) ? 0 : 1;
    }
}

static BenderSignal bender_continue_no_check_inner(BenderFiber *fiber, Bender in, Bender *out);

static BenderSignal bender_continue_no_check(BenderFiber *fiber, Bender in, Bender *out) {
    /* Nested resume: remember the outer task's budget and charge it with
     * what the child spent, on every return path of the inner resume. */
    int32_t outer_left = 0;
    int charge = 0;
    if (bender_resume_depth > 0 && bender_quantum_charge_nested > 0 && bender_vm.quantum) {
        outer_left = bender_vm.quantum_remaining;
        charge = outer_left > 0;
    }
    /* AI-authored automatic quantum: a child that armed a dormant quantum
     * (contention arose while it ran) keeps the fresh slice it was granted;
     * restoring the outer, dormant-sized budget would drop the arming. */
    int dormant_at_entry = bender_vm.quantum_dormant != 0;
    bender_resume_depth++;
    BenderSignal sig = bender_continue_no_check_inner(fiber, in, out);
    bender_resume_depth--;
    if (charge && dormant_at_entry && !bender_vm.quantum_dormant) charge = 0;
    if (charge) {
        int32_t used = BENDER_QUANTUM_BUDGET - bender_vm.quantum_remaining;
        if (used < 0) used = 0;
        int32_t left = outer_left - used;
        bender_vm.quantum_remaining = left > 0 ? left : 1;
    }
    return sig;
}

BENDER_HOT static BenderSignal bender_continue_no_check_inner(BenderFiber *fiber, Bender in, Bender *out) {

    /* M4b-2 quantum driver: every resume — loop-scheduled or direct —
     * starts with a fresh poll budget. UNCONDITIONAL (not gated on
     * quantum): anyone may enable quanta mid-run, and a stale zero
     * budget would suspend at the next poll with zero progress. One
     * predictable store per resume. */
    /* AI-authored automatic quantum: a dormant VM (no contention, decided
     * by the owned turn) grants the dormant budget, so no expiry happens. */
    bender_vm.quantum_remaining = bender_quantum_fresh_budget();
    /* P2 runnext: a direct handoff shares its sender's time slice (Go's
     * inheritTime), set by bender_loop1 for exactly this resume. */
    if (bender_vm.quantum_inherit > 0) {
        if (!bender_vm.quantum_dormant) bender_vm.quantum_remaining = bender_vm.quantum_inherit;
        bender_vm.quantum_inherit = 0;
    }

    BenderFiberStatus old_status = bender_fiber_status(fiber);

#ifdef BENDER_EV
    bender_fiber_did_resume(fiber);
#endif

    /* Clear last value */
    fiber->last_value = bender_wrap_nil();

    /* Phase D3: pending red-zone overflow surfaces here (check-and-
     * clear, mirroring the interrupt block below): the C stack already
     * unwound past the fault by suspension, so raising is safe. */
    if (fiber->stack_overflowed) {
        fiber->stack_overflowed = 0;
        Bender ov = bender_cstringv("fiber native stack overflow");
        fiber->last_value = ov;
        *out = ov;
        bender_fiber_set_status(fiber, BENDER_SIGNAL_ERROR);
        return BENDER_SIGNAL_ERROR;
    }

#ifdef BENDER_EV
    /* M4b-1 cooperative interrupt (see ev/interrupt): a pending
     * request suspends here — before a single instruction runs — so
     * delivery can never land mid-instruction, inside pcall, or in C.
     * A racing wakeup value in `in` is dropped (interrupt wins). */
    if (fiber->interrupt_requested) {
        fiber->interrupt_requested = 0;
        Bender iv = fiber->interrupt_value;
        fiber->interrupt_value = bender_wrap_nil();
        fiber->last_value = iv;
        *out = iv;
        bender_fiber_set_status(fiber, BENDER_SIGNAL_YIELD);
        return BENDER_SIGNAL_YIELD;
    }
#endif

    /* Continue child fiber if it exists */
    if (fiber->child) {
        if (bender_vm.root_fiber == NULL) bender_vm.root_fiber = fiber;
        BenderFiber *child = fiber->child;
        uint32_t instr = (bender_stack_frame(fiber->data + fiber->frame)->pc)[0];
        bender_vm.stackn++;
        BenderSignal sig = bender_continue(child, in, &in);
        bender_vm.stackn--;
        if (bender_vm.root_fiber == fiber) bender_vm.root_fiber = NULL;
        if (sig != BENDER_SIGNAL_OK && !(child->flags & (1 << sig))) {
            *out = in;
            bender_fiber_set_status(fiber, sig);
            fiber->last_value = child->last_value;
            return sig;
        }
        /* Check if we need any special handling for certain opcodes */
        switch (instr & 0x7F) {
            default:
                break;
            case JOP_NEXT: {
                if (sig == BENDER_SIGNAL_OK ||
                        sig == BENDER_SIGNAL_ERROR ||
                        sig == BENDER_SIGNAL_USER0 ||
                        sig == BENDER_SIGNAL_USER1 ||
                        sig == BENDER_SIGNAL_USER2 ||
                        sig == BENDER_SIGNAL_USER3 ||
                        sig == BENDER_SIGNAL_USER4) {
                    in = bender_wrap_nil();
                } else {
                    in = bender_wrap_integer(0);
                }
                break;
            }
        }
        fiber->child = NULL;
    }

    /* Handle new fibers being resumed with a non-nil value */
    if (old_status == BENDER_STATUS_NEW && !bender_checktype(in, BENDER_NIL)) {
        Bender *stack = fiber->data + fiber->frame;
        BenderFunction *func = bender_stack_frame(stack)->func;
        if (func) {
            if (func->def->arity > 0) {
                stack[0] = in;
            } else if (func->def->flags & BENDER_FUNCDEF_FLAG_VARARG) {
                stack[0] = bender_wrap_tuple(bender_tuple_n(&in, 1));
            }
        }
    }

    /* If this is a nested continue (root_fiber already set), root the fiber
     * so it survives GC. bender_collect only marks root_fiber, so without
     * this a nested fiber (e.g., from bender_pcall in a C function) would be
     * invisible to GC and could be collected while actively running. */
    int fiber_rooted = (bender_vm.root_fiber != NULL);
    if (fiber_rooted) {
        bender_gcroot(bender_wrap_fiber(fiber));
    }

    /* Switch onto the target fiber's own native stack. Phase 1.1: the VM
     * dynamic registers always describe the running party, so park the
     * caller's live registers and load the target's parked registers
     * (fresh fibers park zeroes at creation). The target's suspend path
     * (bender_suspend_swap or the trampoline publish above) inverts this
     * exchange on the way out. Fallible work (gcroot) stays above the
     * exchange, where the caller's signal chain is still live. */
    BenderFiber *caller = bender_vm.fiber;
    BenderFiberCtx *caller_ctx = caller ? &caller->ctx : &bender_vm.base_ctx;
    if (caller) {
        bender_vmregs_save(caller);
    } else {
        bender_vmregs_save_base();
    }
    bender_vmregs_load(fiber);

    if (bender_vm.root_fiber == NULL) bender_vm.root_fiber = fiber;
    bender_vm.fiber = fiber;
    bender_fiber_set_status(fiber, BENDER_STATUS_ALIVE);

    fiber->in_value = in;
    fiber->resume_ctx = caller_ctx;
    fiber->resume_fiber = caller;
    /* P3.6: stacks materialize on first resume (never at alloc, so
     * never-run fibers map nothing). Shared fibers re-prime on the
     * lane mapping every resume (parked position is always the
     * committed pc); private fibers map+prime once. One branch each. */
    if (fiber->shared_stack) {
        bender_fiber_shared_prime(fiber);
    } else if (NULL == fiber->native_stack_base) {
        bender_fiber_ensure_native_stack(fiber);
    }
    bender_fiber_ctx_swap(caller_ctx, &fiber->ctx);

    BenderSignal sig = fiber->out_signal;
    bender_vm.fiber = caller;
    if (bender_vm.root_fiber == fiber) bender_vm.root_fiber = NULL;
    bender_fiber_set_status(fiber, sig);
    /* Finished through the trampoline (suspend_swap never publishes OK):
     * no live C frames remain on its stack, so hand the mapping to the
     * warm stack cache (fiber.c). We are back on the caller's stack. */
    if (sig == BENDER_SIGNAL_OK && 0 == fiber->suspend_mode) {
        bender_native_activation_v2_fiber_clear(fiber);
        bender_fiber_native_stack_retire(fiber);
    }
    if (fiber_rooted) {
        bender_gcunroot(bender_wrap_fiber(fiber));
    }
    fiber->last_value = fiber->out_payload;
    *out = fiber->out_payload;

    return sig;
}

/* Enter the main vm loop */
BenderSignal bender_continue(BenderFiber *fiber, Bender in, Bender *out) {
    /* Check conditions */
    BenderSignal tmp_signal = bender_check_can_resume(fiber, out, 0);
    if (tmp_signal) return tmp_signal;
    return bender_continue_no_check(fiber, in, out);
}

/* Enter the main vm loop but immediately raise a signal */
BenderSignal bender_continue_signal(BenderFiber *fiber, Bender in, Bender *out, BenderSignal sig) {
    BenderSignal tmp_signal = bender_check_can_resume(fiber, out, sig != BENDER_SIGNAL_OK);
    if (tmp_signal) return tmp_signal;
    if (sig != BENDER_SIGNAL_OK) {
        BenderFiber *child = fiber;
        while (child->child) child = child->child;
        /* NOTE: We are "smuggling" flags in for later use in an unusal place. This is odd but intentional and
         * saves a bit of memory per fiber rather than creating a new field. There is likely a better way to do this. */
        child->gc.flags &= ~BENDER_FIBER_STATUS_MASK;
        child->gc.flags |= sig << BENDER_FIBER_STATUS_OFFSET;
        child->flags |= BENDER_FIBER_RESUME_SIGNAL;
    }
    return bender_continue_no_check(fiber, in, out);
}

BenderSignal bender_pcall(
    BenderFunction *fun,
    int32_t argc,
    const Bender *argv,
    Bender *out,
    BenderFiber **f) {
    BenderFiber *fiber;
    if (f && *f) {
        fiber = bender_fiber_reset(*f, fun, argc, argv);
    } else {
        fiber = bender_fiber(fun, 64, argc, argv);
    }
    if (f) *f = fiber;
    if (NULL == fiber) {
        *out = bender_cstringv("arity mismatch");
        return BENDER_SIGNAL_ERROR;
    }
    return bender_continue(fiber, bender_wrap_nil(), out);
}

Bender bender_mcall(const char *name, int32_t argc, Bender *argv) {
    /* At least 1 argument */
    if (argc < 1) {
        bender_panicf("method :%s expected at least 1 argument", name);
    }
    /* Find method */
    Bender method = bender_method_lookup(argv[0], name);
    if (bender_checktype(method, BENDER_NIL)) {
        bender_panicf("could not find method :%s for %v", name, argv[0]);
    }
    /* Invoke method */
    return bender_method_invoke(method, argc, argv);
}

/* Setup VM */
int bender_init(void) {
    bender_vm.profile_wpo = 0;
    bender_execmem_init_vm();
    bender_native_activation_v2_init(); BN_VM_INIT();
    bender_poll_v2_generation_clear();
    BENDER_CALLPROF_INIT(); bender_vm.native_leaf_originals = NULL;
    bender_vm.lazyseq_puller = NULL;
    bender_vm_identity_issue();
    BENDER_SITE_INIT();

    {
        const char *e = getenv("BENDER_SCRATCH_BUFFERS");
        bender_vm.scratch_buffers = !e || strcmp(e, "0");
    }
#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
    {
        const char *e = getenv("BENDER_ARRAY_INLINE8");
        bender_vm.array_inline8 = e && !strcmp(e, "1");
    }
#endif
    bender_vm.trace_strict = getenv("BENDER_TRACE_STRICT") != NULL;
#ifdef BENDER_NATIVE_EXECUTORS
    /* Linked descriptor registrations can survive bender_deinit; an explicit
     * registration or later publication sets this flag as soon as it can
     * affect dispatch. */
    bender_vm.native_possible = bender_native_registry_count() != 0;
    bender_vm.native_stepping = 0;
    bender_native_gate_refresh();
#endif
    /* Native-to-native continuation is on unless explicitly disabled, so one
     * binary can run both halves of an A/B with an identical executor set. */
    bender_vm.native_continuation = getenv("BENDER_NATIVE_NO_CONTINUATION") == NULL;
    bender_vm.native_traced = 0;
    bender_vm.native_code_mutated = 0;
    bender_native_calls_refresh();
    /* AI-authored (Phase 3h step 6) kill switch for direct call edges
     * (native_call_edge.c); they then chain through the trampoline. */
#ifdef BENDER_NATIVE_EXECUTORS
    { extern int bender_native_direct_edges;
      bender_native_direct_edges = getenv("BENDER_NATIVE_NO_DIRECT_EDGE") == NULL; }
#endif
    { const char *main_region = getenv("BENDER_NATIVE_MAIN_REGION");
      bender_vm.native_main_region = main_region && !strcmp(main_region,"1");
      const char *cfun = getenv("BENDER_NATIVE_MAIN_CFUN");
      const char *v2 = getenv("BENDER_NATIVE_MAIN_REGION_V2");
      (void)cfun; (void)v2;
      bender_vm.native_main_cfun = 0; /* contained even under old forced controls */ }
    bender_native_private_init();
    /* AI-authored run-time switches (S3-lite, S1-a). These are process-wide
     * ints that executors read without synchronization, so they are
     * written exactly once per process, by the first VM init, before
     * that VM can run native code. Worker VMs initialized later (possibly
     * concurrently) see the claim already taken and never store. */
    native_switches_once();
    memset(bender_vm.native_reason_counts, 0, sizeof(bender_vm.native_reason_counts));
    bender_vm.native_continuations = 0;
    bender_vm.native_continuation_refusals = 0;
    bender_vm.native_returns = 0;
    bender_vm.native_interp_calls = 0;
    bender_vm.native_interp_dispatches = 0; bender_vm.work_sites = NULL;
#ifdef BENDER_ALLOC_COUNT
    bender_vm.alloc_count_buffers = 0;
#endif
    bender_vm.work_allocations = 0;
    bender_vm.work_alloc_bytes = 0;
    bender_vm.work_barrier_calls = 0;
    bender_vm.work_gc_major = 0;
    bender_vm.work_gc_minor = 0;
    bender_vm.work_gc_fiber_minor = 0;
    bender_vm.work_gc_process_minor = 0;

    /* Garbage collection */
    bender_vm.blocks = NULL;
    bender_vm.weak_blocks = NULL;
    bender_vm.string_blocks = NULL;
    bender_vm.sweep_pending[0] = NULL;
    bender_vm.sweep_pending[1] = NULL;
    bender_vm.sweep_pending[2] = NULL;
    bender_vm.gc_quarantine[0] = NULL;
    bender_vm.gc_quarantine[1] = NULL;
    bender_vm.gc_quarantine[2] = NULL;
    bender_vm.gc_quarantine_count = 0;
    bender_vm.next_collection = 0; BENDER_PRESSURE_RESET();
    bender_vm.gc_interval = 0x400000;
    bender_vm.block_count = 0;
    bender_vm.gc_major_live_blocks = 0;
    bender_vm.gc_mark_phase = 0;
    /* Generational policy (Phase 2b-iii): minors run on nursery pressure. */
    bender_vm.gc_minor_phase = 0;
    bender_vm.gc_young_bytes = 0;
    bender_vm.gc_minor_threshold = 256 * 1024;
    /* AI-authored minor reclamation state (gc_minor_reclaim.c). */
    bender_vm.gc_minor_release = 0;
    bender_vm.gc_weak_lost = 0;
    bender_vm.gc_old_clean = 0;
    bender_vm.gc_weak_set = NULL;
    bender_vm.gc_weak_count = 0;
    bender_vm.gc_weak_used = 0;
    bender_vm.gc_weak_cap = 0;
    bender_vm.gc_pages_emptied = 0;
    bender_vm.gc_pages_listed = 0;
    bender_vm.gc_promoted = 0;
    bender_vm.gc_live_bytes = 0;
    /* Step 1 (process heaps): owner-id source starts empty (0 reserved). */
    bender_vm.gc_owner_next = 0;
    /* Step P1 (proc processes): pid serials start empty (0 reserved). */
    bender_vm.proc_serial = 0;
    /* P3.3 gate: no strict fibers yet (spawn-isolated sets it). */
    bender_vm.heap_strict_live = 0;
    /* P3.5c allocation attribution starts clear (spawn sets it). */
    bender_vm.gc_alloc_ctx = NULL;
    /* P3.6: lane-shared stack unmapped until first shared resume;
     * opt-in read once (any set value enables). */
    bender_vm.shared_stack_base = NULL;
    bender_vm.shared_stack = NULL;
    bender_vm.shared_stack_size = 0;
    bender_vm.shared_stack_committed = NULL;
    /* P3.6 shared C stacks default ON for ev-task + proc fibers: the
     * spawn profile shows per-spawn stack malloc-large + OS zero-fill
     * as the dominant density cost (~1 stack per actor). Opt OUT with
     * BENDER_SHARED_STACKS=0 (generators and C-frame yields keep private
     * stacks regardless — suspend discipline, enforced at fiber_new). */
    {
        const char *ssflag = getenv("BENDER_SHARED_STACKS");
        bender_vm.shared_stacks_on = !(NULL != ssflag && 0 == strcmp(ssflag, "0"));
    }
    /* AI-authored warm stack cache (fiber.c): starts empty; default on,
     * BENDER_FIBER_STACK_CACHE=0 restores one mapping per fiber. */
    bender_vm.stack_cache_count = 0;
    bender_vm.stack_maps = 0;
    bender_vm.stack_cache_reuses = 0;
    bender_vm.stack_cache_retires = 0;
#ifdef BENDER_WINDOWS
    /* Stacks are malloc'd there and retire is a no-op: report it off. */
    bender_vm.stack_cache_on = 0;
#else
    {
        const char *scflag = getenv("BENDER_FIBER_STACK_CACHE");
        bender_vm.stack_cache_on = !(NULL != scflag && 0 == strcmp(scflag, "0"));
    }
#endif

    bender_symcache_init();

    /* Initialize gc roots */
    bender_vm.roots = NULL;
    bender_vm.root_count = 0;
    bender_vm.root_capacity = 0;

    /* Initialize shadow root stack (Phase 2b-i) */
    bender_vm.shadow_roots = NULL;
    bender_vm.shadow_count = 0;
    bender_vm.shadow_capacity = 0;

    /* Slab allocator state starts empty (Phase 2b-iii, lazy). */
    bender_vm.slab_state = NULL;

    /* Scratch memory */
    bender_vm.user = NULL;
    bender_vm.scratch_mem = NULL;
    bender_vm.scratch_len = 0;
    bender_vm.scratch_cap = 0;

    /* Sandbox flags */
    bender_vm.sandbox_flags = 0;

    /* Initialize registry */
    bender_vm.registry = NULL;
    bender_vm.registry_cap = 0;
    bender_vm.registry_count = 0;
    bender_vm.registry_dirty = 0;

    /* Initialize abstract registry */
    bender_vm.abstract_registry = bender_table(0);
    bender_gcroot(bender_wrap_table(bender_vm.abstract_registry));
    bender_vm.record_types = NULL; /* AI-authored: lazy (record.c) */

    /* B7.1 named proc registry: lazy (NULL until proc/register runs;
     * NULL reads exactly like an empty table at every use site). */
    bender_vm.proc_registry = NULL;

    /* Traversal */
    bender_vm.traversal = NULL;
    bender_vm.traversal_base = NULL;
    bender_vm.traversal_top = NULL;

    /* Core env */
    bender_vm.core_env = NULL;

    /* Auto suspension */
    bender_vm.auto_suspend = 0;

    bender_vm.quantum = 0;
    bender_vm.quantum_remaining = 0;
    /* AI-authored automatic quantum: armed until an owned turn proves the
     * VM uncontested (quantum_auto.c). */
    bender_vm.quantum_dormant = 0;
    bender_vm.quantum_posts = 0;
    bender_vm.quantum_io = 0;
    bender_quantum_charge_init();
#ifdef BENDER_EV
    /* The event loop requeues a fiber when its quantum expires.
     * BENDER_TIMESLICE=0 restores cooperative scheduling. */
    {
        const char *tsenv = getenv("BENDER_TIMESLICE");
        if (NULL == tsenv || strcmp(tsenv, "0") != 0) {
            bender_vm.quantum = 1;
        }
    }
#endif

    /* Dynamic bindings */
    bender_vm.top_dyns = NULL;

    /* Seed RNG */
    bender_rng_seed(bender_default_rng(), 0);
#ifdef BENDER_OPCODE_HISTOGRAM
    atexit(bender_oph_dump);
#endif

    /* Fibers */
    bender_vm.fiber = NULL;
    bender_vm.root_fiber = NULL;
    bender_vm.stackn = 0;
    /* Phase D: fault handler (process-once) + this thread's alt stack,
     * before any fiber can run here. */
    bender_fiber_growstack_init();
    /* Phase 1.1/2a: no active compilation, clean host register park. */
    bender_vm.compiler_stack = NULL;
    bender_vm.base_signal_buf = NULL;
    bender_vm.base_return_reg = NULL;
    bender_vm.base_coerce_error = 0;
    bender_vm.base_stackn = 0;
    bender_vm.base_gc_suspend = 0;

#ifdef BENDER_EV
    bender_ev_init();
    bender_abstract_home_register();
#endif
#ifdef BENDER_NET
    bender_net_init();
#endif
    bender_poll_v2_generation_activate();
    return 0;
}

/* AI-authored (auto-PGO): a recorded run is only replayable by a build if it
 * had no effects beyond reading argv/stdin/sources and writing stdout/stderr.
 * Every effectful runtime operation already passes through
 * bender_sandbox_assert, so that single chokepoint marks the run: subprocesses,
 * network, FFI, file writes/creation/removal, threads, signals, chroot and
 * dynamic modules. Reads (FS_READ) and env reads are fine; os/setenv notes its
 * effect explicitly. Non-thread-local on purpose: worker threads count too. */
static int bender_auto_workload_active;
static volatile int bender_auto_workload_effect;
static const char *volatile bender_auto_workload_effect_name;

void bender_profile_note_effect(const char *what) {
    if (bender_auto_workload_active && !bender_auto_workload_effect) {
        bender_auto_workload_effect_name = what;
        bender_auto_workload_effect = 1;
    }
}

static void bender_auto_workload_note_flags(uint32_t f) {
    if (!bender_auto_workload_active || bender_auto_workload_effect) return;
    if (f & BENDER_SANDBOX_SUBPROCESS) bender_profile_note_effect("subprocess");
    else if (f & BENDER_SANDBOX_NET) bender_profile_note_effect("network");
    else if (f & BENDER_SANDBOX_FFI) bender_profile_note_effect("ffi");
    else if (f & (BENDER_SANDBOX_FS_WRITE | BENDER_SANDBOX_FS_TEMP))
        bender_profile_note_effect("file-write");
    else if (f & BENDER_SANDBOX_THREADS) bender_profile_note_effect("threads");
    else if (f & BENDER_SANDBOX_SIGNAL) bender_profile_note_effect("signal");
    else if (f & BENDER_SANDBOX_CHROOT) bender_profile_note_effect("chroot");
    else if (f & BENDER_SANDBOX_DYNAMIC_MODULES) bender_profile_note_effect("dynamic-modules");
}

/* Disable some features at runtime with no way to re-enable them */
void bender_sandbox(uint32_t flags) {
    bender_sandbox_assert(BENDER_SANDBOX_SANDBOX);
    bender_vm.sandbox_flags |= flags;
}

void bender_sandbox_assert(uint32_t forbidden_flags) {
    bender_auto_workload_note_flags(forbidden_flags);
    if (forbidden_flags & bender_vm.sandbox_flags) {
        bender_panic("operation forbidden by sandbox");
    }
}

/* Total recorded calls across the live table. Flushes first so
 * C-side cached counts land in the tables, then sums tables only. */
static int64_t bender_profile_total_calls(void) {
    int64_t total = 0;
    if (NULL != bender_vm.profile_table) {
        bender_profile_flush();
        {
            const BenderKV *kvs;
            int32_t cap, count, i;
            bender_dictionary_view(bender_wrap_table(bender_vm.profile_table), &kvs, &count, &cap);
            for (i = 0; i < cap; i++) {
                const BenderKV *kv = kvs + i;
                if (bender_checktype(kv->key, BENDER_NIL)) continue;
                total += bender_unwrap_integer(bender_table_get(
                    bender_unwrap_table(kv->value), bender_ckeywordv("calls")));
            }
        }
    }
    return total;
}

/* AOT launchers keep their auto-PGO destination in this VM thread rather
 * than process-wide env, so spawned interpreters cannot inherit it. */
static BENDER_THREAD_LOCAL char *bender_auto_profile_output;

void bender_profile_auto_output(const char *path) {
    char *copy = NULL;
    if (path && *path) {
        size_t len = strlen(path) + 1;
        copy = malloc(len);
        if (copy) memcpy(copy, path, len);
    }
    free(bender_auto_profile_output);
    bender_auto_profile_output = copy;
}

/* Auto-PGO workload provenance. An auto-profiled run is only useful as
 * release evidence if a build can replay it, so the AOT launcher hands its
 * exact argv here and the io.c choke points report stdin consumption and
 * stdout bytes. A companion <profile>.workload record is published beside
 * the profile, using the same vocabulary as the explicit --pgo cache record
 * (:args/:argv/:has-stdin/:stdin-bytes) plus an explicit :replayable
 * verdict. Everything below is inert unless the launcher armed it. */
#define BENDER_AUTO_WORKLOAD_STDIN_MAX (1024 * 1024)

static BENDER_THREAD_LOCAL char **bender_auto_workload_argv;
static BENDER_THREAD_LOCAL int bender_auto_workload_argc;
static BENDER_THREAD_LOCAL unsigned long bender_auto_workload_image;
static BENDER_THREAD_LOCAL int bender_auto_workload_armed;
static BENDER_THREAD_LOCAL int bender_auto_workload_stdin;
static BENDER_THREAD_LOCAL uint64_t bender_auto_workload_hash;
static BENDER_THREAD_LOCAL uint64_t bender_auto_workload_out;
/* AI-authored: build-time source-content tag (see tools/mkimage.ben,
 * BENDER_AOT_SRC_HASH). Recorded with the run so a later build only reuses
 * evidence observed against byte-identical sources. */
static BENDER_THREAD_LOCAL char *bender_auto_workload_src_hash;
/* AI-authored: monotonic ms when the launcher armed this run. A run is worth
 * recording if it made enough calls OR ran long enough: native loops make few
 * calls but still carry type evidence (BENDER_AUTO_PGO_MIN_MS, default 50). */
static BENDER_THREAD_LOCAL int64_t bender_auto_workload_start_ms;

static int64_t bender_auto_now_ms(void) {
#ifdef BENDER_GETTIME
    struct timespec ts;
    if (0 != bender_gettime(&ts, BENDER_TIME_MONOTONIC)) return 0;
    return (int64_t) ts.tv_sec * 1000 + (int64_t) (ts.tv_nsec / 1000000);
#else
    uint64_t ns;
    return bender_clock_now_ns(&ns) ? (int64_t) (ns / 1000000) : 0;
#endif
}

static BENDER_THREAD_LOCAL char *bender_auto_workload_path_tag;

static char *bender_auto_dup(const char *tag) {
    char *copy = NULL;
    if (NULL != tag && '\0' != *tag) {
        size_t len = strlen(tag) + 1;
        copy = malloc(len);
        if (copy) memcpy(copy, tag, len);
    }
    return copy;
}

/* `tag` names the sources' content; `path_tag` the source path, so two apps
 * that share an output basename keep separate evidence. */
void bender_profile_auto_source_hash(const char *tag, const char *path_tag) {
    free(bender_auto_workload_src_hash);
    free(bender_auto_workload_path_tag);
    bender_auto_workload_src_hash = bender_auto_dup(tag);
    bender_auto_workload_path_tag = bender_auto_dup(path_tag);
}

void bender_profile_auto_workload(int argc, char **argv, unsigned long image_bytes) {
    int i;
    bender_auto_workload_armed = 0;
    bender_auto_workload_argc = 0;
    bender_auto_workload_hash = 1469598103934665603ULL; /* FNV-1a 64 offset */
    bender_auto_workload_out = 0;
    bender_auto_workload_stdin = 0;
    if (argc < 1 || NULL == argv) return;
    bender_auto_workload_argv = malloc(sizeof(char *) * (size_t) argc);
    if (NULL == bender_auto_workload_argv) return;
    for (i = 0; i < argc; i++) {
        size_t len = (NULL == argv[i]) ? 1 : strlen(argv[i]) + 1;
        char *copy = malloc(len);
        if (NULL == copy) return; /* keep what copied; the record stays honest */
        if (NULL == argv[i]) copy[0] = '\0';
        else memcpy(copy, argv[i], len);
        bender_auto_workload_argv[bender_auto_workload_argc++] = copy;
    }
    bender_auto_workload_image = image_bytes;
    bender_auto_workload_start_ms = bender_auto_now_ms();
    bender_auto_workload_effect = 0;
    bender_auto_workload_effect_name = NULL;
    bender_auto_workload_armed = 1;
    bender_auto_workload_active = 1;
}

void bender_profile_note_stdin(void) {
    if (bender_auto_workload_armed) bender_auto_workload_stdin = 1;
}

void bender_profile_note_stdout(const void *bytes, size_t len) {
    const unsigned char *p = (const unsigned char *) bytes;
    size_t i;
    if (!bender_auto_workload_armed || NULL == p) return;
    for (i = 0; i < len; i++) {
        bender_auto_workload_hash ^= (uint64_t) p[i];
        bender_auto_workload_hash *= 1099511628211ULL;
    }
    bender_auto_workload_out += (uint64_t) len;
}

static void bender_auto_workload_free(void) {
    int i;
    for (i = 0; i < bender_auto_workload_argc; i++)
        free(bender_auto_workload_argv[i]);
    free(bender_auto_workload_argv);
    bender_auto_workload_argv = NULL;
    bender_auto_workload_argc = 0;
    bender_auto_workload_armed = 0;
    free(bender_auto_workload_src_hash);
    bender_auto_workload_src_hash = NULL;
    free(bender_auto_workload_path_tag);
    bender_auto_workload_path_tag = NULL;
}

/* Write the companion record for a just-published profile. Non-replayable
 * runs are recorded with :replayable false and a reason: never silently
 * promoted, never silently dropped. */
static int bender_auto_workload_write(const char *dest) {
    BenderTable *rec;
    BenderArray *args;
    BenderBuffer *joined;
    BenderBuffer *text;
    Bender stdin_bytes = bender_wrap_nil();
    const char *reason = NULL;
    int has_stdin = 0;
    int i;
    char path[4096];
    FILE *f;
    int ok = 0;
    if (!bender_auto_workload_armed || NULL == dest || '\0' == *dest) return 0;
    if (strlen(dest) + 1 > sizeof(path)) return 0;
    /* argv[0] is the binary; the workload is what follows, exactly as the
     * explicit --pgo path records it. */
    args = bender_array(bender_auto_workload_argc);
    bender_gcroot(bender_wrap_array(args));
    joined = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(joined));
    for (i = 1; i < bender_auto_workload_argc; i++) {
        const char *a = bender_auto_workload_argv[i];
        const char *c;
        bender_array_push(args, bender_cstringv(a));
        if (i > 1) bender_buffer_push_u8(joined, ' ');
        bender_buffer_push_cstring(joined, a);
        for (c = a; *c != '\0'; c++) {
            /* :args is a space-joined string parsed by aot-words, so an
             * argument carrying whitespace or quotes cannot round-trip. */
            if (*c == ' ' || *c == '\t' || *c == '\n' || *c == '\r' ||
                    *c == '"' || *c == '\'' || *c == '\\')
                reason = "unquotable-argv";
        }
    }
    if (bender_auto_workload_effect && NULL == reason) {
        static char effect_reason[64];
        snprintf(effect_reason, sizeof(effect_reason), "side-effect-%s",
                 bender_auto_workload_effect_name ? bender_auto_workload_effect_name : "unknown");
        reason = effect_reason;
    }
    if (bender_auto_workload_stdin) {
#if defined(_WIN32)
        if (NULL == reason) reason = "stdin-capture-unsupported";
#else
        struct stat st;
        if (0 == fstat(0, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 &&
                st.st_size <= (off_t) BENDER_AUTO_WORKLOAD_STDIN_MAX) {
            BenderBuffer *sb = bender_buffer((int32_t) st.st_size + 1);
            ssize_t got;
            bender_gcroot(bender_wrap_buffer(sb));
            got = pread(0, sb->data, (size_t) st.st_size, 0);
            if (got == (ssize_t) st.st_size) {
                stdin_bytes = bender_stringv(sb->data, (int32_t) got);
                has_stdin = 1;
            } else if (NULL == reason) {
                reason = "stdin-unreadable";
            }
            bender_gcunroot(bender_wrap_buffer(sb));
        } else if (NULL == reason) {
            /* terminal, pipe, or oversized redirect: not reproducible */
            reason = "stdin-not-replayable";
        }
#endif
    }
    rec = bender_table(12);
    bender_gcroot(bender_wrap_table(rec));
    bender_table_put(rec, bender_ckeywordv("version"), bender_wrap_integer(1));
    bender_table_put(rec, bender_ckeywordv("source"), bender_ckeywordv("auto-pgo"));
    if (bender_vm.profile_wpo) bender_profile_wpo_record(rec);
    bender_table_put(rec, bender_ckeywordv("args"),
                    bender_stringv(joined->data, joined->count));
    bender_table_put(rec, bender_ckeywordv("argv"), bender_wrap_array(args));
    bender_table_put(rec, bender_ckeywordv("has-stdin"), bender_wrap_boolean(has_stdin));
    bender_table_put(rec, bender_ckeywordv("stdin-bytes"), stdin_bytes);
    bender_table_put(rec, bender_ckeywordv("replayable"),
                    bender_wrap_boolean(NULL == reason));
    bender_table_put(rec, bender_ckeywordv("reason"),
                    (NULL == reason) ? bender_wrap_nil() : bender_ckeywordv(reason));
    bender_table_put(rec, bender_ckeywordv("binary"),
                    (bender_auto_workload_argc > 0)
                    ? bender_cstringv(bender_auto_workload_argv[0])
                    : bender_wrap_nil());
    bender_table_put(rec, bender_ckeywordv("image-bytes"),
                    bender_wrap_number((double) bender_auto_workload_image));
    bender_table_put(rec, bender_ckeywordv("stdout-bytes"),
                    bender_wrap_number((double) bender_auto_workload_out));
    bender_table_put(rec, bender_ckeywordv("path-tag"),
                    bender_auto_workload_path_tag
                    ? bender_cstringv(bender_auto_workload_path_tag)
                    : bender_wrap_nil());
    bender_table_put(rec, bender_ckeywordv("wall-ms"),
                    bender_wrap_number((double) (bender_auto_now_ms() - bender_auto_workload_start_ms)));
    bender_table_put(rec, bender_ckeywordv("source-hash"),
                    bender_auto_workload_src_hash
                    ? bender_cstringv(bender_auto_workload_src_hash)
                    : bender_wrap_nil());
    {   /* printable identity for the run's observed output */
        char hash[32];
        snprintf(hash, sizeof(hash), "%016llx",
                 (unsigned long long) bender_auto_workload_hash);
        bender_table_put(rec, bender_ckeywordv("stdout-hash"), bender_cstringv(hash));
    }
    text = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(text));
    bender_formatb(text, "%j", bender_wrap_table(rec));
    snprintf(path, sizeof(path), "%s", dest);
    f = fopen(path, "wb");
    if (NULL != f) {
        ok = (size_t) text->count == fwrite(text->data, 1, (size_t) text->count, f);
        fputc('\n', f);
        if (0 != fclose(f)) ok = 0;
    }
    bender_gcunroot(bender_wrap_buffer(text));
    bender_gcunroot(bender_wrap_table(rec));
    bender_gcunroot(bender_wrap_buffer(joined));
    bender_gcunroot(bender_wrap_array(args));
    return ok;
}

/* AI-authored: publish a run's evidence so a reader that sees the profile
 * always finds its workload record: the record is written first (to a private
 * name derived from the exclusive .pending reservation) and installed without
 * replacement, and only then is the profile linked in. If either no-replace
 * install loses a race, nothing of ours stays behind. */
static int bender_auto_workload_publish(const char *pending, const char *completed) {
    char wl[4100], tmp[4100];
    if (strlen(completed) + sizeof(".workload") > sizeof(wl) ||
            strlen(pending) + sizeof(".workload") > sizeof(tmp)) return 0;
    snprintf(wl, sizeof(wl), "%s.workload", completed);
    snprintf(tmp, sizeof(tmp), "%s.workload", pending);
    if (!bender_auto_workload_write(tmp)) { remove(tmp); remove(pending); return 0; }
#if defined(_WIN32)
    if (!MoveFileA(tmp, wl)) {
        if (INVALID_FILE_ATTRIBUTES != GetFileAttributesA(completed) || !DeleteFileA(wl) ||
                !MoveFileA(tmp, wl)) { remove(tmp); remove(pending); return 0; }
    }
    if (!MoveFileA(pending, completed)) { remove(wl); remove(pending); return 0; }
#else
    if (0 != link(tmp, wl)) {
        /* An existing record next to an absent profile is an orphan (an
         * interrupted publish or a removed profile): replace it once. A record
         * beside a live profile belongs to that profile: leave it alone. */
        struct stat st;
        if (0 == stat(completed, &st) || 0 != unlink(wl) || 0 != link(tmp, wl)) {
            unlink(tmp); unlink(pending); return 0;
        }
    }
    unlink(tmp);
    if (0 != link(pending, completed)) { unlink(wl); unlink(pending); return 0; }
    unlink(pending);
#endif
    return 1;
}

/* AI-authored: sanitizer builds keep full teardown on the exit path by
 * default, so leak and use-after-free checking still cover it. */
#if defined(__SANITIZE_ADDRESS__)
#define BENDER_TEARDOWN_SANITIZED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(leak_sanitizer)
#define BENDER_TEARDOWN_SANITIZED 1
#endif
#endif
#ifndef BENDER_TEARDOWN_SANITIZED
#define BENDER_TEARDOWN_SANITIZED 0
#endif

static void bender_deinit_impl(int for_exit);

#ifdef BENDER_EV
int bender_vm_is_deinitializing(void) {
    return bender_explicit_deinit;
}

static BenderSignal bender_deinit_explicit(Bender *payload) {
    BenderTryState state;
    BenderSignal sig = bender_try(&state);
    if (!sig) {
        /* A reusable VM stays alive until its lanes exit. Process exit has
         * a separate path that can terminate stragglers. */
        bender_ev_drain_lane_exits();
        bender_deinit_impl(0);
    }
    bender_restore(&state);
    if (sig) *payload = state.payload;
    return sig;
}
#endif

/* Clear all memory associated with the VM */
void bender_deinit(void) {
#ifdef BENDER_EV
    if (bender_explicit_deinit) return;
    /* Generated native polls may borrow the raw interrupt counter. Run
     * teardown tasks via bytecode, which can defer its effect. The
     * executable-memory binders leave the hooks disabled during the drain. */
    int (*jit_entry)(BenderFuncDef *, Bender *) = bender_vm.auto_jit_entry;
    int (*jit_loop)(const uint32_t *, unsigned, unsigned, Bender *) = bender_vm.auto_jit_loop;
    bender_explicit_deinit = 1;
    bender_vm.auto_jit_entry = NULL;
    bender_vm.auto_jit_loop = NULL;
#ifdef BENDER_NATIVE_EXECUTORS
    bender_native_gate_refresh();
#endif
    Bender payload;
    BenderSignal sig = bender_deinit_explicit(&payload);
    bender_explicit_deinit = 0;
    if (sig) {
        bender_vm.auto_jit_entry = jit_entry;
        bender_vm.auto_jit_loop = jit_loop;
#ifdef BENDER_NATIVE_EXECUTORS
        bender_native_gate_refresh();
#endif
        bender_signalv(sig, payload);
    }
#else
    bender_deinit_impl(0);
#endif
}

/* AI-authored process-exit teardown (see bender.h). BENDER_FULL_TEARDOWN
 * is the kill switch: set and not "0" forces full teardown, "0" forces the
 * exit path even in a sanitizer build. BENDER_TEARDOWN_TRACE reports the
 * chosen mode on stderr. */
void bender_deinit_for_exit(void) {
    const char *full_env = getenv("BENDER_FULL_TEARDOWN");
    int full = BENDER_TEARDOWN_SANITIZED;
    const char *trace = getenv("BENDER_TEARDOWN_TRACE");
    if (NULL != full_env && '\0' != *full_env)
        full = strcmp(full_env, "0") != 0;
    if (NULL != trace && '\0' != *trace)
        fprintf(stderr, "teardown: %s\n", full ? "exit-full" : "exit-fast");
    bender_deinit_impl(!full);
}

static void bender_deinit_impl(int for_exit) {
    bender_vm.auto_jit_entry = NULL;
#ifdef BENDER_JIT_LOOP_PROBE
    bender_vm.auto_jit_loop = NULL;
#endif
    bender_native_activation_v2_deinit(); BN_VM_END();
    bender_poll_v2_generation_clear();
#ifdef BENDER_ALLOC_COUNT
    /* Debug-only exact per-VM GC births, without backtrace/census overhead. */
    if (getenv("BENDER_ALLOC_COUNT")) {
        /* A private file avoids contaminating merged child stdout/stderr
         * (suite-ev asserts exact subprocess output). Open append per dump
         * so subprocesses and lane VMs contribute to the same workload. */
        const char *path = getenv("BENDER_ALLOC_COUNT_OUT");
        FILE *out = path ? fopen(path, "a") : stderr;
        if (out) {
            fprintf(out, "alloc-count gc=%llu buffers=%llu bytes=%llu\n",
                    (unsigned long long) bender_vm.work_allocations,
                    (unsigned long long) bender_vm.alloc_count_buffers,
                    (unsigned long long) bender_vm.work_alloc_bytes);
            if (path) fclose(out);
        }
    }
#endif
    bender_work_site_finish();
    BENDER_SITE_DEINIT();
#ifdef BENDER_EV
    /* Publish shutdown before profile flushing or GC can stall the loop. */
    bender_abstract_home_unregister();
#endif
    /* The private AOT destination or explicit BENDER_PROFILE_OUT dumps on
     * every exit path, including os/exit, before VM teardown. Auto-PGO
     * applies the minimum-call threshold; explicit output preserves its
     * existing policy. Override the floor with BENDER_AUTO_PGO_MIN_CALLS. */
    if (NULL != bender_vm.profile_table) {
        const char *pout = bender_auto_profile_output ? bender_auto_profile_output : getenv("BENDER_PROFILE_OUT");
        bender_profile_maybe_stats();
        if (NULL != pout && '\0' != *pout) {
            int dump = 1;
            if (bender_auto_profile_output || NULL != getenv("BENDER_AUTO_PGO_ACTIVE")) {
                const char *minenv = getenv("BENDER_AUTO_PGO_MIN_CALLS");
                long mincalls = (NULL == minenv || '\0' == *minenv)
                    ? 10000L : strtol(minenv, NULL, 10);
                const char *msenv = getenv("BENDER_AUTO_PGO_MIN_MS");
                long minms = (NULL == msenv || '\0' == *msenv)
                    ? 50L : strtol(msenv, NULL, 10);
                int64_t elapsed = bender_auto_workload_armed
                    ? bender_auto_now_ms() - bender_auto_workload_start_ms : 0;
                if (bender_profile_total_calls() < mincalls && elapsed < minms) {
                    dump = 0;
                    /* A run too small to qualify leaves a marker; after
                     * BENDER_AUTO_PGO_SMALL_RUNS of them for these sources the
                     * launcher stops profiling (they never will qualify). */
                    if (bender_auto_profile_output && bender_auto_workload_src_hash) {
                        const char *dot = strstr(bender_auto_profile_output, ".jdn.");
                        if (dot) {
                            char marker[4200];
                            int i;
                            for (i = 0; i < 3; i++) {
                                FILE *mf;
                                snprintf(marker, sizeof(marker), "%.*s.small-%s-%d",
                                         (int) (dot + 4 - bender_auto_profile_output),
                                         bender_auto_profile_output,
                                         bender_auto_workload_src_hash, i);
                                mf = fopen(marker, "rb");
                                if (mf) { fclose(mf); continue; }
                                mf = fopen(marker, "wb");
                                if (mf) fclose(mf);
                                break;
                            }
                        }
                    }
                }
            }
            if (dump) {
                bender_profile_dump(pout);
                /* A forced run first writes to an exclusively reserved
                 * .pending sidecar. Publish only its completed dump. */
                if (bender_auto_profile_output) {
                    size_t len = strlen(pout);
                    if (len > 8 && !strcmp(pout + len - 8, ".pending")) {
                        char *completed = malloc(len - 8 + sizeof(".jdn"));
                        if (completed) {
                            const char *first = strstr(pout, ".jdn.first-");
                            if (first && first < pout + len - 8) {
                                size_t base_len = (size_t) (first - pout) + 4;
                                memcpy(completed, pout, base_len);
                                completed[base_len] = '\0';
                            } else {
                                memcpy(completed, pout, len - 8);
                                memcpy(completed + len - 8, ".jdn", sizeof(".jdn"));
                            }
                            /* No replacement: a parallel first run or builder
                             * may already have installed the base profile. Only
                             * the writer that actually published the profile
                             * describes it (see bender_auto_workload_publish). */
                            bender_auto_workload_publish(pout, completed);
                            free(completed);
                        }
                    }
                }
            }
            bender_vm.profile_table = NULL;
            bender_native_calls_refresh();
        }
    }
    /* AI-authored: the launcher reserved an exclusive <key>.jdn.*.pending
     * sidecar for this run. A published dump already unlinked/moved it, but
     * a run below the minimum-call floor (or one whose collector was stopped
     * or whose publication failed) would otherwise leave an empty reservation
     * behind on every run. The reservation was created exclusively by this run
     * (a per-pid name for forced runs, a per-slot name for slot runs), so
     * removing it can never touch another live collector's file: a slot
     * reservation is only ever taken by one process at a time. ENOENT is the
     * normal already-published case. Explicit BENDER_PROFILE_OUT paths are never
     * auto outputs and are never removed here. */
    if (bender_auto_profile_output) {
        size_t len = strlen(bender_auto_profile_output);
        if (len > 8 && !strcmp(bender_auto_profile_output + len - 8, ".pending"))
            remove(bender_auto_profile_output);
    }
    bender_profile_auto_output(NULL);
    bender_auto_workload_free();
#ifdef BENDER_EV
    /* Before the heap goes: it reads the live tasks' fibers and procs, and
     * detaches this VM from the (heap-allocated) ctl inbox channels. */
    bender_ev_retire_live_procs();
#endif
    if (for_exit) {
        /* Finalizers only. The heap, its slab pages and the GC arena
         * stay mapped for the exiting process, so arena teardown
         * (including BENDER_GC_ARENA_TEARDOWN=protect) does not run on
         * this path; BENDER_FULL_TEARDOWN=1 restores it. */
        bender_clear_memory_for_exit();
    } else {
        bender_clear_memory();
    }
    /* Cached stacks belong to no fiber, so clear_memory never sees them.
     * At most a handful of mappings: unmap them on both paths so the
     * cache count always matches a fresh bender_init. */
    bender_fiber_stack_cache_clear();
    bender_symcache_deinit();
    bender_free(bender_vm.roots);
    bender_vm.roots = NULL;
    bender_vm.root_count = 0;
    bender_vm.root_capacity = 0;
    bender_free(bender_vm.shadow_roots);
    bender_vm.shadow_roots = NULL;
    bender_vm.shadow_count = 0;
    bender_vm.shadow_capacity = 0;
    /* Full teardown: slab pages went with clear_memory above; drop the
     * state itself. Exit path: pages and state are left to the exiting
     * process unfreed; a leak checker reports them, which is why the
     * forced BENDER_FULL_TEARDOWN=0 test runs turn LeakSanitizer off. */
    if (!for_exit) bender_free(bender_vm.slab_state);
    bender_vm.slab_state = NULL;
    bender_vm.abstract_registry = NULL;
    bender_vm.record_types = NULL;
    bender_vm.native_leaf_originals = NULL;
    bender_vm.proc_registry = NULL;
    bender_vm.core_env = NULL;
    bender_vm.top_dyns = NULL;
    bender_vm.user = NULL;
    bender_free(bender_vm.traversal_base);
    bender_vm.fiber = NULL;
    bender_vm.root_fiber = NULL;
    bender_free(bender_vm.registry);
    bender_vm.registry = NULL;
#ifdef BENDER_EV
    bender_ev_deinit();
#endif
#ifdef BENDER_NET
    bender_net_deinit();
#endif
}
