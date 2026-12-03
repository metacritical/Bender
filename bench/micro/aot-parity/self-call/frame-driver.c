/* AI-authored private host for the emitted static image. */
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
#error "This experiment requires its result and descriptor checks"
#endif

extern const BenderNativeCode fib_frame_code;
#ifdef FIB_FRAME_AUDIT
void fib_frame_proof(BenderFunction *, BenderFunction *, const char *);
void fib_frame_attest_begin(BenderFiber *, BenderFunction *);
void fib_frame_attest_end(const char *);
#endif

static uint64_t now_ns(void) {
    struct timespec t;
    assert(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

__attribute__((noinline))
static void once(BenderFunction *fib, uint64_t *ns, const char *attest) {
    Bender arg = bender_wrap_number(20), result;
    BenderFiber *f = bender_fiber(fib, 64, 1, &arg);
    assert(f);
    bender_gcroot(bender_wrap_fiber(f));
#ifdef FIB_FRAME_AUDIT
    if (attest) fib_frame_attest_begin(f, fib);
#else
    (void)attest;
#endif
    uint64_t start = ns ? now_ns() : 0;
    BenderSignal sig;
    do {
        sig = bender_continue(f, bender_wrap_nil(), &result);
    } while (sig == BENDER_SIGNAL_INTERRUPT);
    if (ns) *ns = now_ns() - start;
    assert(sig == BENDER_SIGNAL_OK && bender_u64(result) == bender_u64(bender_wrap_number(6765)));
#ifdef FIB_FRAME_AUDIT
    if (attest) fib_frame_attest_end(attest);
#endif
    bender_gcunroot(bender_wrap_fiber(f));
}

/* Hidden host hook, linked into this emitted image only. `fib` is fixture
 * selection, not admission: the production registration verifier separately
 * checks every word and the shape of that live definition. */
int fib_frame_host(BenderTable *env, int argc, char **argv) {
    assert(argc >= 3);
    const char *arm = argv[1], *action = argv[2];
    Bender v = bender_table_get(env, bender_ckeywordv("frame-tier-fib"));
    assert(bender_checktype(v, BENDER_FUNCTION));
    BenderFunction *fib = bender_unwrap_function(v);
    assert(fib->def->bytecode_length == fib_frame_code.length &&
           !memcmp(fib->def->bytecode, fib_frame_code.words, sizeof(uint32_t) * fib_frame_code.length));
    assert(!fib->def->native_code && !bender_vm.profile_table);
    bender_vm.quantum = 1;
    if (!strcmp(arm, "frame")) {
        assert(bender_vm.native_continuation && bender_native_register(fib, &fib_frame_code));
    } else if (!strcmp(arm, "old")) {
        assert(bender_vm.native_continuation && bender_native_register(fib, &fib_code));
    } else {
        assert(!strcmp(arm, "vm") || !strcmp(arm, "aot"));
    }
    if (!strcmp(action, "once")) {
        assert(argc == 3);
        once(fib, NULL, arm);
        puts("result,6765");
    } else if (!strcmp(action, "warm")) {
        assert(argc == 5);
        unsigned warmups = (unsigned)strtoul(argv[3], NULL, 10);
        unsigned samples = (unsigned)strtoul(argv[4], NULL, 10);
        assert(warmups && samples);
        for (unsigned i = 0; i < warmups; ++i) once(fib, NULL, NULL);
        for (unsigned i = 0; i < samples; ++i) {
            uint64_t ns;
            once(fib, &ns, NULL);
            printf("sample,%" PRIu64 ",6765\n", ns);
        }
#ifdef FIB_FRAME_AUDIT
    } else if (!strcmp(action, "prove")) {
        assert(argc == 4 && !strcmp(arm, "frame"));
        v = bender_table_get(env, bender_ckeywordv("frame-tier-peer"));
        assert(bender_checktype(v, BENDER_FUNCTION));
        fib_frame_proof(fib, bender_unwrap_function(v), argv[3]);
#endif
    } else {
        fputs("unsupported private benchmark invocation\n", stderr);
        return 2;
    }
    return 0;
}
