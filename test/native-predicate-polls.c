/* AI-authored native-vs-VM differential for the interrupt polls of the
 * executor core-predicate fast path (src/core/native_predicates.c, call
 * ladder in tools/loop-executor-call.ben). Built against native.c from
 * test/fixtures/native-predicate-polls.ben under every matrix case of
 * test/suite-native-diff.sh.
 *
 * 1. VM poll table: each core predicate is run alone in the VM under a large
 *    quantum and the polls its body spends are measured; one call costs that
 *    plus the caller's call poll. Predicates whose boot body calls `type`
 *    cost 2, nil? empty? truthy? true? false? cost 1.
 * 2. Differential: pred-direct (constant callees) and pred-dyn (callees from
 *    a slot, every predicate) run natively and in the VM under quantum
 *    budgets 1..8, 11 and the build's own budget. Results, interrupt counts
 *    and the interrupted (function, PC) of every interrupt must be identical.
 *    Budget 2 makes the VM interrupt inside number? and friends (the body's
 *    call to `type`): the native side must hand that call to the VM.
 * 3. The fast path really runs: without a quantum the native runs make no
 *    interpreted Bender-function call except the `type`-based predicates on
 *    abstract arguments, which are left to the VM: (type x) of an abstract is
 *    its type's name, and abstracts whose types are named "number" and
 *    "table" (built here) make number? and table? true.
 *
 * With BENDER_CODEGEN_SUPEROPS=0 (a second suite-native-diff.sh fixture
 * run) the call sites are push + JOP_CALL instead of JOP_CALL_1, so the
 * unfused call ladder is covered as well. */
#include "state.h"
#include "fiber.h"
#include NATIVE_EXECUTOR_C
#include NATIVE_IDS_H
#include "native-diff-harness.h"

typedef struct { BenderFunction *fn; const BenderNativeCode *code; uint64_t *entries; } Target;

static const BenderAbstractType AB_NUMBER = { .name = "number" };
static const BenderAbstractType AB_TABLE = { .name = "table" };

static int count_op(BenderFunction *fn, uint32_t op) {
    int n = 0;
    for (int32_t pc = 0; pc < fn->def->bytecode_length; pc++)
        n += (fn->def->bytecode[pc] & 0x7F) == op;
    return n;
}

/* Budget 1 parks on the same unexecuted call without progress (documented
 * interpreter policy), so its quantum is dropped after 100 interrupts; other
 * budgets are traced to completion. */
#define TRACE_MAX 4096
typedef struct {
    BenderSignal signal;
    Bender value;
    int interrupts;
    int in_pred; /* interrupts whose innermost frame is a core predicate */
    const BenderFuncDef *defs[TRACE_MAX];
    int pcs[TRACE_MAX];
} Trace;

static const char *pred_names[] = {
    "nil?", "empty?", "symbol?", "keyword?", "string?", "number?",
    "boolean?", "function?", "cfunction?", "table?", "struct?", "array?",
    "tuple?", "buffer?", "fiber?", "truthy?", "true?", "false?"
};
#define NPRED ((int)(sizeof pred_names / sizeof pred_names[0]))
static const BenderFuncDef *pred_defs[NPRED];

static int is_pred_def(const BenderFuncDef *d) {
    for (int i = 0; i < NPRED; i++) if (pred_defs[i] == d) return 1;
    return 0;
}

/* Run fn(args) to completion; budget > 0 sets every resume's poll budget
 * (bender_vm.quantum_inherit), budget 0 keeps the build's own. */
static void run_trace(BenderFunction *fn, int native, const BenderNativeCode *code,
                      int budget, int argc, const Bender *argv, Trace *t) {
    BenderFiber *f = bender_fiber(fn, 64, argc, argv);
    bender_gcroot(bender_wrap_fiber(f));
    if (native) assert(bender_native_register(fn, code));
    else fn->def->native_code = NULL;
    bender_vm.quantum = 1;
    t->interrupts = 0;
    t->in_pred = 0;
    t->signal = BENDER_SIGNAL_OK;
    t->value = bender_wrap_nil();
    int cap = budget == 1 || (budget == 0 && TEST_BUDGET == 1) ? 100 : TRACE_MAX - 1;
    for (int i = 0; i < 2 * TRACE_MAX; i++) {
        Bender x = bender_wrap_nil();
        if (budget > 0 && bender_vm.quantum) bender_vm.quantum_inherit = budget;
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &x);
        bender_vm.quantum_inherit = 0;
        if (s == BENDER_SIGNAL_OK || s == BENDER_SIGNAL_ERROR) {
            t->signal = s;
            t->value = x;
            break;
        }
        assert(s == BENDER_SIGNAL_INTERRUPT);
        BenderStackFrame *fr = bender_fiber_frame(f);
        const BenderFuncDef *d = fr->func ? fr->func->def : NULL;
        t->defs[t->interrupts] = d;
        t->pcs[t->interrupts] = nxh_pc_of(f);
        if (is_pred_def(d)) t->in_pred++;
        t->interrupts++;
        if (t->interrupts == cap) bender_vm.quantum = 0;
        assert(t->interrupts < TRACE_MAX);
    }
    bender_vm.quantum = 0;
    bender_gcunroot(bender_wrap_fiber(f));
}

static void same_trace(const char *what, int budget, const Trace *vm, const Trace *nat) {
    if (vm->signal != nat->signal || !bender_equals(vm->value, nat->value) ||
            vm->interrupts != nat->interrupts) {
        fprintf(stderr, "%s budget %d: vm %d interrupts -> %s, native %d interrupts -> %s\n",
                what, budget, vm->interrupts, (const char *) bender_formatc("%v", vm->value),
                nat->interrupts, (const char *) bender_formatc("%v", nat->value));
    }
    assert(vm->signal == BENDER_SIGNAL_OK && nat->signal == BENDER_SIGNAL_OK);
    assert(bender_equals(vm->value, nat->value));
    assert(vm->interrupts == nat->interrupts && "interrupt count differs");
    for (int i = 0; i < vm->interrupts; i++) {
        if (vm->defs[i] != nat->defs[i] || vm->pcs[i] != nat->pcs[i]) {
            fprintf(stderr, "%s budget %d: interrupt %d at %s pc %d (vm) vs %s pc %d (native)\n",
                    what, budget, i,
                    vm->defs[i] && vm->defs[i]->name ? (const char *) vm->defs[i]->name : "?", vm->pcs[i],
                    nat->defs[i] && nat->defs[i]->name ? (const char *) nat->defs[i]->name : "?", nat->pcs[i]);
        }
        assert(vm->defs[i] == nat->defs[i] && vm->pcs[i] == nat->pcs[i] && "interrupt point differs");
    }
}

static Bender value_of(const char *name) {
    Bender x;
    assert(bender_resolve(nxh_env, bender_csymbol(name), &x));
    bender_gcroot(x);
    return x;
}

/* Polls the VM spends in one call of predicate p on x: the call's own poll
 * plus what its body spends when run alone. */
static int vm_call_polls(Bender p, Bender x) {
    BenderFunction *fn = bender_unwrap_function(p);
    BenderFiber *f = bender_fiber(fn, 64, 1, &x);
    bender_gcroot(bender_wrap_fiber(f));
    bender_vm.quantum = 1;
    bender_vm.quantum_inherit = 1000;
    Bender out = bender_wrap_nil();
    BenderSignal s = bender_continue(f, bender_wrap_nil(), &out);
    int used = 1000 - bender_vm.quantum_remaining;
    bender_vm.quantum = 0;
    bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(f));
    assert(s == BENDER_SIGNAL_OK);
    return 1 + used;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    nxh_init(argv[1]);
    BenderFunction *direct = nxh_lookup("pred-direct");
    BenderFunction *dyn = nxh_lookup("pred-dyn");
    Target td = { direct, &NX_CODE(pred_direct), &NX_ENTRIES(pred_direct) };
    Target ty = { dyn, &NX_CODE(pred_dyn), &NX_ENTRIES(pred_dyn) };

#ifdef TEST_NATIVE_DISABLED
    assert(!bender_native_register(direct, td.code));
    assert(!direct->def->native_code);
    puts("default-off: predicate-poll registration refused");
    bender_deinit();
    return 0;
#endif

    {
        const char *sup = getenv("BENDER_CODEGEN_SUPEROPS");
        int gen1 = sup && !strcmp(sup, "0");
        if (gen1) assert(count_op(direct, JOP_CALL_1) == 0 && count_op(direct, JOP_CALL) >= 7);
        else assert(count_op(direct, JOP_CALL_1) >= 7 && count_op(dyn, JOP_CALL_1) >= 1);
        printf("call sites: %s\n", gen1 ? "push + call (generation 1)" : "call1 (generation 2)");
    }

    for (int i = 0; i < NPRED; i++) {
        Bender p = value_of(pred_names[i]);
        assert(bender_checktype(p, BENDER_FUNCTION));
        pred_defs[i] = bender_unwrap_function(p)->def;
    }

    /* 1. The VM poll table. */
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    printf("VM polls per call:");
    for (int i = 0; i < NPRED; i++) {
        Bender p = value_of(pred_names[i]);
        Bender x = !strcmp(pred_names[i], "empty?") ? nxh_run("@[]") : bender_wrap_integer(1);
        int polls = vm_call_polls(p, x);
        const char *n = pred_names[i];
        int expect = (!strcmp(n, "nil?") || !strcmp(n, "empty?") || !strcmp(n, "truthy?") ||
                      !strcmp(n, "true?") || !strcmp(n, "false?")) ? 1 : 2;
        printf(" %s=%d", n, polls);
        assert(polls == expect && "boot predicate VM poll count changed");
    }
    printf("\n");
#endif

    Bender preds = value_of("type-preds");
    Bender values = value_of("all-values");
    Bender iters = value_of("iterables");
    Bender empty_only = nxh_run("[empty?]");
    bender_gcroot(empty_only);
    Bender a_direct[2] = { values, iters };
    Bender a_dyn[2] = { preds, values };
    Bender a_dyn_empty[2] = { empty_only, iters };
    BenderArray *fk = bender_array(2);
    bender_array_push(fk, bender_wrap_abstract(bender_abstract(&AB_NUMBER, 8)));
    bender_array_push(fk, bender_wrap_abstract(bender_abstract(&AB_TABLE, 8)));
    Bender fakes = bender_wrap_array(fk);
    bender_gcroot(fakes);
    Bender a_direct_ab[2] = { fakes, iters };
    Bender a_dyn_ab[2] = { preds, fakes };
    /* vm_calls: interpreted calls the native run still makes without a
     * quantum, one per `type`-based predicate call on an abstract: 4 such
     * predicates in pred-direct, 13 in type-preds; all-values holds one
     * abstract (a parser), `fakes` two. */
    struct { const char *what; const Target *t; const Bender *args; uint64_t vm_calls; } runs[] = {
        { "pred-direct", &td, a_direct, 4 },
        { "pred-dyn", &ty, a_dyn, 13 },
        { "pred-dyn empty?", &ty, a_dyn_empty, 0 },
        { "pred-direct abstract", &td, a_direct_ab, 8 },
        { "pred-dyn abstract", &ty, a_dyn_ab, 26 },
    };
    static const int budgets[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 11 };
    static Trace vm, nat;
    int in_pred_budget2 = 0;
    for (size_t r = 0; r < sizeof runs / sizeof runs[0]; r++) {
        for (size_t b = 0; b < sizeof budgets / sizeof budgets[0]; b++) {
            run_trace(runs[r].t->fn, 0, runs[r].t->code, budgets[b], 2, runs[r].args, &vm);
            uint64_t e0 = *runs[r].t->entries;
            run_trace(runs[r].t->fn, 1, runs[r].t->code, budgets[b], 2, runs[r].args, &nat);
            assert(*runs[r].t->entries > e0 && "native descriptor never entered");
            same_trace(runs[r].what, budgets[b], &vm, &nat);
            if (budgets[b] == 2) in_pred_budget2 += vm.in_pred;
            printf("%s budget %d: %d interrupts (%d inside a predicate) -> %g\n", runs[r].what,
                   budgets[b], nat.interrupts, nat.in_pred, bender_unwrap_number(nat.value));
        }
    }
#ifndef BENDER_NO_INTERPRETER_INTERRUPT
    /* Budget 2 must reach the case where the VM interrupts inside a
     * predicate's body, or the matrix is not testing the deopt. */
    assert(in_pred_budget2 > 0 && "budget 2 never interrupted inside a predicate");
#endif

    /* 3. No quantum: the predicates never reach the interpreter natively. */
    static NxhRun vm0, nat0;
    for (size_t r = 0; r < sizeof runs / sizeof runs[0]; r++) {
        uint64_t c0 = bender_vm.native_interp_calls;
        nxh_run_fn(runs[r].t->fn, 0, runs[r].t->code, 0, 2, runs[r].args, &vm0);
        uint64_t c1 = bender_vm.native_interp_calls;
        nxh_run_fn(runs[r].t->fn, 1, runs[r].t->code, 0, 2, runs[r].args, &nat0);
        uint64_t c2 = bender_vm.native_interp_calls;
        nxh_same(&vm0, &nat0);
        printf("%s without quantum: %llu interpreted calls in the VM, %llu native\n", runs[r].what,
               (unsigned long long)(c1 - c0), (unsigned long long)(c2 - c1));
        assert(c1 - c0 > 0 && c2 - c1 == runs[r].vm_calls && "core predicate fast path not taken");
    }
    /* number? and table? see the abstract types' names: 1 + 8, plus 4 for
     * truthy? on each fake, plus 128 per empty iterable (six in iterables). */
    {
        Bender a2[2] = { fakes, iters };
        nxh_run_fn(direct, 1, td.code, 0, 2, a2, &nat0);
        printf("pred-direct on abstracts named number/table: %g\n", bender_unwrap_number(nat0.value));
        assert(bender_equals(nat0.value, bender_wrap_number(1 + 8 + 4 + 4 + 6 * 128)));
    }
    bender_deinit();
    return 0;
}
