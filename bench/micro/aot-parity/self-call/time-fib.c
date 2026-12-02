/* AI-authored, shared VM/native benchmark driver. The separate witness links
 * the same executor object and archive, and wraps the executor out of band. */
#define _POSIX_C_SOURCE 200809L
#include "state.h"
#include "fiber.h"
#include "fib-executor.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef NDEBUG
#error "The benchmark requires its result and descriptor checks"
#endif

#ifdef BENDER_FIB_WITNESS
static BenderNativeCode watch_code;
const BenderNativeCode *const fib_watch = &watch_code;
static unsigned pushed[2], parked[2], vm_calls[2];

static int call_site(BenderFuncDef *d, const uint32_t *pc) {
    if (pc == d->bytecode + 5) return 0;
    if (pc == d->bytecode + 7) return 1;
    return -1;
}

static BenderNativeStep watch_execute(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
    int32_t caller = f->frame;
    BenderNativeStep step = fib_code.execute(f, d, pc);
    if (step == BENDER_NATIVE_FRAME) {
        int site = call_site(d, bender_stack_frame(f->data + caller)->pc);
        assert(site >= 0 && f->frame != caller);
        pushed[site]++;
    } else {
        assert(f->frame == caller);
        int site = call_site(d, *pc);
        if (step == BENDER_NATIVE_INTERRUPT) {
            assert(site >= 0 && f->stacktop == f->stackstart);
            parked[site]++;
        } else if (site >= 0) {
            vm_calls[site]++;
        }
    }
    return step;
}
#else
const BenderNativeCode *const fib_watch = NULL;
#endif

static uint64_t now_ns(void) {
    struct timespec t;
    assert(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static double once(BenderFunction *fib, Bender arg, uint64_t *ns) {
    BenderFiber *f = bender_fiber(fib, 64, 1, &arg);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
    Bender v;
    BenderSignal sig;
    uint64_t start = ns ? now_ns() : 0;
    do {
        sig = bender_continue(f, bender_wrap_nil(), &v);
    } while (sig == BENDER_SIGNAL_INTERRUPT);
    if (ns) *ns = now_ns() - start;
    assert(sig == BENDER_SIGNAL_OK && bender_checktype(v, BENDER_NUMBER));
    assert(bender_u64(v) == bender_u64(bender_wrap_number(6765)));
    bender_gcunroot(bender_wrap_fiber(f));
    return bender_unwrap_number(v);
}

static BenderFunction *load_fib(BenderTable *env, const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f && !fseek(f, 0, SEEK_END));
    long size = ftell(f);
    assert(size > 0 && !fseek(f, 0, SEEK_SET));
    char *source = calloc((size_t)size + 1, 1);
    assert(source && fread(source, 1, (size_t)size, f) == (size_t)size && !fclose(f));
    assert(bender_dostring(env, source, path, NULL) == BENDER_SIGNAL_OK);
    free(source);
    Bender value;
    assert(bender_resolve(env, bender_csymbol("fib"), &value));
    assert(bender_checktype(value, BENDER_FUNCTION));
    BenderFunction *fib = bender_unwrap_function(value);
    assert(fib->def->bytecode_length == fib_code.length &&
           !memcmp(fib->def->bytecode, fib_code.words, sizeof(uint32_t) * (size_t)fib_code.length));
    return fib;
}

int main(int argc, char **argv) {
    assert(argc == 5 || argc == 7);
    int native = !strcmp(argv[2], "native");
    assert(native || !strcmp(argv[2], "vm"));
    assert(!strcmp(argv[3], "20"));
    int warm = !strcmp(argv[4], "warm");
    assert(warm ? argc == 7 : (argc == 5 && !strcmp(argv[4], "once")));

    bender_init();
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderFunction *fib = load_fib(env, argv[1]);
    const BenderNativeCode *code = &fib_code;
#ifdef BENDER_FIB_WITNESS
    assert(native && !warm);
    watch_code = fib_code;
    watch_code.execute = watch_execute;
    code = fib_watch;
#endif
    if (native) assert(bender_native_register(fib, code));
    else assert(!fib->def->native_code);
    assert(!bender_vm.profile_table && !(fib->gc.flags & BENDER_FUNCFLAG_TRACE));
    bender_vm.quantum = 1;  /* ordinary fresh VM budget on each resume */
    Bender arg = bender_wrap_number(strtol(argv[3], NULL, 10));
    if (warm) {
        unsigned warmups = (unsigned)strtoul(argv[5], NULL, 10);
        unsigned samples = (unsigned)strtoul(argv[6], NULL, 10);
        for (unsigned i = 0; i < warmups; ++i) once(fib, arg, NULL);
        for (unsigned i = 0; i < samples; ++i) {
            uint64_t ns;
            double result = once(fib, arg, &ns);
            printf("sample,%" PRIu64 ",%.0f\n", ns, result);
        }
    } else {
        printf("result,%.0f\n", once(fib, arg, NULL));
    }
#ifdef BENDER_FIB_WITNESS
    assert(pushed[0] == 10944 && pushed[1] == 10945);
    assert(parked[0] == 58 && parked[1] == 51);
    assert(vm_calls[0] == 1 && vm_calls[1] == 0);
    assert(!bender_vm.native_continuations && !bender_vm.native_interp_calls &&
           !bender_vm.native_returns && !bender_vm.native_interp_dispatches);
    printf("witness,quantum=%d,push=%u/%u,park=%u/%u,vm-call=%u/%u\n", BENDER_QUANTUM_BUDGET,
           pushed[0], pushed[1], parked[0], parked[1], vm_calls[0], vm_calls[1]);
#endif
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
}
