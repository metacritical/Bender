/* AI-authored paired benchmark of the linked VM-owned chain adapter. */
#include "state.h"
#include "fiber.h"
#include "execmem.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef CHAIN_PROBE
static uint64_t bench_attempts;
static uint64_t bench_hits;
#define BENDER_CHAIN_ATTEMPT() (++bench_attempts)
#define BENDER_CHAIN_HIT() (++bench_hits)
#endif
#include "chain.c"

enum { BLOCKS = 12, CALLS = 200000, WARMUP_CALLS = 20000 };

static const char batch_source[] =
    "(fn [root calls]"
    "  (var sum 0)"
    "  (for i 0 calls (+= sum (root (+ i 0.5) (- calls i))))"
    "  sum)";

static void require(int ok, const char *message) {
    if (!ok) {
        fprintf(stderr, "wpo_chain_vm: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static BenderFunction *load_function(BenderTable *env, const char *source, const char *name) {
    Bender value;
    require(bender_dostring(env, source, name, &value) == BENDER_SIGNAL_OK &&
            bender_checktype(value, BENDER_FUNCTION), "fixture did not evaluate to a function");
    bender_gcroot(value);
    return bender_unwrap_function(value);
}

static BenderFuncDef *chain_leaf(BenderFunction *root) {
    BenderFuncDef *outer = root->def;
    require(outer->defs_length == 1 && !outer->native_code, "expected an unregistered outer definition");
    BenderFuncDef *middle = outer->defs[0];
    require(middle->defs_length == 1 && !middle->native_code, "expected an unregistered middle definition");
    BenderFuncDef *leaf = middle->defs[0];
    require(leaf->defs_length == 0, "expected an innermost leaf definition");
    return leaf;
}

static uint64_t number_bits(double value) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static uint64_t expected_bits(int calls) {
    /* Twice the sum of (i + 1/2) * (calls - i). All scaled partial sums
     * are below 2^53, so the products and the accumulation are exact. */
    uint64_t twice_sum = 0;
    for (int i = 0; i < calls; ++i)
        twice_sum += (2 * (uint64_t)i + 1) * (uint64_t)(calls - i);
    return number_bits((double)twice_sum * 0.5);
}

static uint64_t monotonic_ns(void) {
    struct timespec now;
    require(clock_gettime(CLOCK_MONOTONIC, &now) == 0, "cannot read monotonic clock");
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

static void run_batch(BenderFunction *batch, BenderFunction *root, int attached,
                      int block, int order, int calls, uint64_t expected) {
    const char *mode = attached ? "attached" : "unregistered";
    Bender args[] = {bender_wrap_function(root), bender_wrap_integer(calls)};
    BenderFiber *fiber = bender_fiber(batch, 128, 2, args);
    require(fiber != NULL, "cannot allocate batch fiber");
    bender_gcroot(bender_wrap_fiber(fiber));
    /* Clear prior batches' garbage before starting the clock. In-batch GC
     * remains enabled and is part of each measurement. */
    bender_collect();
    require(bender_vm.native_gate, "native gate must be open in both modes");

    Bender result;
#ifdef CHAIN_PROBE
    bench_attempts = 0;
    bench_hits = 0;
#else
    uint64_t start = monotonic_ns();
#endif
    BenderSignal signal = bender_continue(fiber, bender_wrap_nil(), &result);
#ifndef CHAIN_PROBE
    uint64_t elapsed = monotonic_ns() - start;
#endif
    require(chain_leaf(root)->native_code == (attached ? &chain_code : NULL),
            "leaf ownership changed during batch");
    if (signal != BENDER_SIGNAL_OK) {
        fprintf(stderr, "wpo_chain_vm: %s block %d: batch signal %d\n", mode, block, signal);
        bender_stacktrace(fiber, result);
        exit(EXIT_FAILURE);
    }
    bender_gcunroot(bender_wrap_fiber(fiber));
    require(bender_checktype(result, BENDER_NUMBER), "batch did not return a numeric checksum");
    uint64_t bits = number_bits(bender_unwrap_number(result));
    if (bits != expected) {
        fprintf(stderr, "wpo_chain_vm: %s block %d: checksum %016" PRIx64
                ", expected %016" PRIx64 "\n", mode, block, bits, expected);
        exit(EXIT_FAILURE);
    }
#ifdef CHAIN_PROBE
    /* One entry is possible per root call. Allow occasional guard refusals
     * (such as GC pressure), but require at least 99% native coverage. */
    uint64_t work = (uint64_t)calls;
    int valid_counts = attached
        ? bench_hits > 0 && bench_hits * 100 >= work * 99 &&
          bench_hits <= bench_attempts && bench_attempts <= work
        : bench_attempts == 0 && bench_hits == 0;
    if (!valid_counts) {
        fprintf(stderr, "wpo_chain_vm: %s block %d: calls=%d attempts=%" PRIu64
                " hits=%" PRIu64 "\n", mode, block, calls, bench_attempts, bench_hits);
        exit(EXIT_FAILURE);
    }
    if (block != 0)
        printf("%d,%d,%s,%d,%016" PRIx64 ",%" PRIu64 ",%" PRIu64 "\n",
               block, order, mode, calls, bits, bench_attempts, bench_hits);
#else
    if (block != 0)
        printf("%d,%d,%s,%d,%016" PRIx64 ",%.6f\n",
               block, order, mode, calls, bits, (double)elapsed / 1e6);
#endif
}

int main(void) {
    bender_execmem_forbid();
    require(bender_init() == 0, "cannot initialize Bender");
    bender_vm.quantum = 0;
    /* Isolate arithmetic entry from the independent RET fusion policy. */
    bender_vm.native_continuation = 0;
    require(!bender_vm.auto_jit_entry && !bender_vm.auto_jit_loop, "JIT must be disabled");
    require(!bender_native_force_deopt, "forced native deoptimization must be disabled");

    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    BenderFunction *batch = load_function(env, batch_source, "wpo-chain-batch");
    BenderFunction *roots[] = {
        load_function(env, CHAIN_SOURCE, "wpo-chain-root"),
        load_function(env, CHAIN_SOURCE, "wpo-chain-root")
    };
    BenderFuncDef *control_leaf = chain_leaf(roots[0]);
    BenderFuncDef *attached_leaf = chain_leaf(roots[1]);
    require(control_leaf != attached_leaf && !control_leaf->native_code &&
            !attached_leaf->native_code, "expected distinct unregistered leaves");
    require(bender_ssa_chain_attach(roots[1]), "linked chain attachment failed");
    require(!chain_leaf(roots[0])->native_code && chain_leaf(roots[1])->native_code,
            "expected a descriptor on only the attached leaf");
    require(bender_native_registry_count() == 0, "expected no lazy descriptor publication");

    uint64_t expected = expected_bits(WARMUP_CALLS);
    run_batch(batch, roots[0], 0, 0, 0, WARMUP_CALLS, expected);
    run_batch(batch, roots[1], 1, 0, 0, WARMUP_CALLS, expected);

    expected = expected_bits(CALLS);
#ifdef CHAIN_PROBE
    puts("block,order,mode,calls,bits,attempts,hits");
#else
    puts("block,order,mode,calls,bits,ms");
#endif
    for (int block = 1; block <= BLOCKS; ++block) {
        int first = (block - 1) % 2;
        run_batch(batch, roots[first], first, block, 1, CALLS, expected);
        run_batch(batch, roots[1 - first], 1 - first, block, 2, CALLS, expected);
    }
    require(fflush(stdout) == 0, "cannot write benchmark CSV");
    bender_deinit();
    return EXIT_SUCCESS;
}
