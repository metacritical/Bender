/* AI-authored shared helpers for native-vs-VM differential tests that drive a
 * generated executor descriptor (see test/native-identity-key.c and
 * test/native-puti.c). Include after state.h/fiber.h and the generated
 * native.c. Everything is static; no production code is touched.
 *
 * run_fn() executes `fn` twice per call site: once with its native_code
 * cleared (the VM is the oracle) and once with the descriptor registered.
 * With a quantum budget both runs are driven through bender_continue until
 * completion and their parked PC traces are compared. Budget 1 legitimately
 * parks on the same unexecuted edge without progress (documented interpreter
 * policy), so after 100 interrupts the quantum is disabled to finish. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef BENDER_QUANTUM_BUDGET
#define BENDER_QUANTUM_BUDGET 200
#endif
#define TEST_BUDGET BENDER_QUANTUM_BUDGET

#define NXH_CAT_(a, b) a##b
#define NXH_CAT(a, b) NXH_CAT_(a, b)
/* NXID_<name> comes from the generated ids.h (manifest id of the function). */
#define NXH_CODE_(id) NXH_CAT(NXH_CAT(nx_, id), _code)
#define NX_CODE(name) NXH_CODE_(NXID_##name)
#define NXH_ENT_(id) NXH_CAT(NXH_CAT(nx_, id), _entries)
/* Native entry counter of a function: proves the descriptor actually ran. */
#define NX_ENTRIES(name) NXH_ENT_(NXID_##name)

static BenderTable *nxh_env;

static Bender nxh_run(const char *src) {
    Bender out = bender_wrap_nil();
    int sig = bender_dostring(nxh_env, src, "native-diff", &out);
    if (sig != 0) {
        fprintf(stderr, "native-diff source failed (signal %d): %s\n", sig, src);
        assert(!"bender_dostring failed");
    }
    return out;
}

static BenderFunction *nxh_lookup(const char *name) {
    Bender x;
    assert(bender_resolve(nxh_env, bender_csymbol(name), &x));
    assert(bender_checktype(x, BENDER_FUNCTION));
    return bender_unwrap_function(x);
}

static void nxh_load(const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    char *src = malloc((size_t)size + 1);
    assert(src);
    assert(fread(src, 1, (size_t)size, file) == (size_t)size);
    fclose(file);
    src[size] = 0;
    assert(!bender_dostring(nxh_env, src, path, NULL));
    free(src);
}

static void nxh_init(const char *fixture) {
    bender_init();
    bender_vm.quantum = 0;
    nxh_env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(nxh_env));
    nxh_load(fixture);
}

static int nxh_pc_of(BenderFiber *f) {
    BenderStackFrame *fr = bender_fiber_frame(f);
    if (!fr->func || !fr->func->def || !fr->func->def->bytecode) return -2;
    return (int)(fr->pc - fr->func->def->bytecode);
}

typedef struct {
    BenderSignal signal; /* final signal: OK or ERROR */
    Bender value;        /* result, or the error value */
    int interrupts;
    int pcs[512];
} NxhRun;

/* Run fn(args...) to completion under `budget`. native=0 clears the
 * descriptor (VM oracle); native=1 registers `code`. */
static void nxh_run_fn(BenderFunction *fn, int native, const BenderNativeCode *code,
                       int budget, int argc, const Bender *argv, NxhRun *r) {
    BenderFiber *f = bender_fiber(fn, 64, argc, argv);
    bender_gcroot(bender_wrap_fiber(f));
    if (native) assert(bender_native_register(fn, code));
    else fn->def->native_code = NULL;
    bender_vm.quantum = budget;
    r->interrupts = 0;
    r->signal = BENDER_SIGNAL_OK;
    r->value = bender_wrap_nil();
    for (int i = 0; i < 4096; i++) {
        Bender x = bender_wrap_nil();
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &x);
        if (s == BENDER_SIGNAL_OK || s == BENDER_SIGNAL_ERROR) {
            r->signal = s;
            r->value = x;
            break;
        }
        assert(s == BENDER_SIGNAL_INTERRUPT);
        if (r->interrupts < 512) r->pcs[r->interrupts] = nxh_pc_of(f);
        r->interrupts++;
        if (r->interrupts == 100) bender_vm.quantum = 0;
        assert(r->interrupts < 512);
    }
    bender_vm.quantum = 0;
    bender_gcunroot(bender_wrap_fiber(f));
}

/* AI-authored: like nxh_run_fn, but with a run-time poll budget. The
 * `budget` of nxh_run_fn only enables the quantum (every resume starts with
 * the compile-time BENDER_QUANTUM_BUDGET); this variant hands every resume
 * exactly `budget` polls through bender_vm.quantum_inherit, so one build can
 * check interrupt-PC parity at several budgets. */
static void nxh_run_fn_budget(BenderFunction *fn, int native, const BenderNativeCode *code,
                              int budget, int argc, const Bender *argv, NxhRun *r) {
    BenderFiber *f = bender_fiber(fn, 64, argc, argv);
    bender_gcroot(bender_wrap_fiber(f));
    if (native) assert(bender_native_register(fn, code));
    else fn->def->native_code = NULL;
    bender_vm.quantum = 1;
    r->interrupts = 0;
    r->signal = BENDER_SIGNAL_OK;
    r->value = bender_wrap_nil();
    for (int i = 0; i < 4096; i++) {
        Bender x = bender_wrap_nil();
        bender_vm.quantum_inherit = budget;
        BenderSignal s = bender_continue(f, bender_wrap_nil(), &x);
        if (s == BENDER_SIGNAL_OK || s == BENDER_SIGNAL_ERROR) {
            r->signal = s;
            r->value = x;
            break;
        }
        assert(s == BENDER_SIGNAL_INTERRUPT);
        if (r->interrupts < 512) r->pcs[r->interrupts] = nxh_pc_of(f);
        r->interrupts++;
        if (r->interrupts == 400) bender_vm.quantum = 0;
        assert(r->interrupts < 512);
    }
    bender_vm.quantum = 0;
    bender_vm.quantum_inherit = 0;
    bender_gcunroot(bender_wrap_fiber(f));
}

/* Differential: identical signal, result/error text and interrupt PC trace.
 * Error values are compared by their formatted text. */
static void nxh_same(const NxhRun *a, const NxhRun *b) {
    assert(a->signal == b->signal);
    if (a->signal == BENDER_SIGNAL_OK) {
        assert(bender_equals(a->value, b->value));
    } else {
        const uint8_t *sa = bender_formatc("%v", a->value);
        char *ca = strdup((const char *)sa);
        const uint8_t *sb = bender_formatc("%v", b->value);
        if (strcmp(ca, (const char *)sb))
            fprintf(stderr, "error text differs:\n  vm:     %s\n  native: %s\n", ca, (const char *)sb);
        assert(!strcmp(ca, (const char *)sb));
        free(ca);
    }
    assert(a->interrupts == b->interrupts);
    int n = a->interrupts < 512 ? a->interrupts : 512;
    for (int i = 0; i < n; i++) assert(a->pcs[i] == b->pcs[i]);
}
