/* Compare signed-i32 and binary64 C entries against the same VM fixture.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#include <assert.h>
#include <errno.h>
#include <fenv.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "machine-i32-fixture.h"

enum { source_argc = 3, machine_argc = 4 };

typedef struct {
    int32_t limit;
    int32_t last_request;
} Budget;

static int room(void *user, int32_t count) {
    Budget *budget = user;
    assert(count == budget->last_request + 1);
    budget->last_request = count;
    return count <= budget->limit;
}

static uint64_t bits(double value) {
    uint64_t raw;
    memcpy(&raw, &value, sizeof raw);
    return raw;
}

static void seed_flags(void) {
    assert(!feclearexcept(FE_ALL_EXCEPT));
    assert(!feraiseexcept(FE_DIVBYZERO));
}

static void check_vm(Bender root, const Bender *args, double expected, int expected_flags) {
    Bender out;
    /* The VM constructs its own child from the source arguments. */
    assert(bender_pcall(bender_unwrap_function(root), source_argc, args, &out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NUMBER));
    assert(bits(bender_unwrap_number(out)) == bits(expected));
    assert(fetestexcept(FE_ALL_EXCEPT) == expected_flags);
}

static void check_entry(I32Entry *entry, const BenderSsaMachineContext *context, Bender root,
                        const Bender *args, int hit, int32_t requests, double expected,
                        int expected_flags) {
    Budget *budget = context->user;
    double out = -0.0;
    int32_t polls = -1;
    budget->last_request = 0;
    seed_flags();
    assert(entry(context, root, machine_argc, args, &out, &polls) == hit);
    assert(budget->last_request == requests);
    assert(fegetround() == FE_TONEAREST);
    if (hit) {
        assert(bits(out) == bits(expected) && polls == requests);
        assert(fetestexcept(FE_ALL_EXCEPT) == expected_flags);
    } else {
        assert(bits(out) == bits(-0.0) && polls == -1);
        assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
        check_vm(root, args, expected, expected_flags);
    }
}

static void check_numbers(const BenderSsaMachineContext *context, Bender root, Bender token) {
    const struct {
        double x, y, offset, expected;
    } hits[] = {
        {6, 3, 2, 10},
        {-6, -3, -2, -10},
        {0.0, 0.0, 0.0, 0.0},
        {-7, 7, 7, 0.0},              /* Exact cancellation yields +0. */
        {INT32_MAX, 0, 0, INT32_MAX},
        {INT32_MIN, 0, 0, INT32_MIN},
        {INT32_MAX - 1, 0, -1, INT32_MAX},
        {INT32_MIN + 1, 0, 1, INT32_MIN},
        {INT32_MAX - 1, 1, 1, INT32_MAX},
        {INT32_MIN + 1, -1, -1, INT32_MIN},
        {INT32_MIN, 0, INT32_MIN, 0.0} /* Subtracting INT32_MIN can succeed. */
    };
    for (size_t i = 0; i < sizeof hits / sizeof *hits; ++i) {
        const Bender args[] = {bender_wrap_number(hits[i].x), bender_wrap_number(hits[i].y),
                               bender_wrap_number(hits[i].offset), token};
        seed_flags();
        check_vm(root, args, hits[i].expected, FE_DIVBYZERO);
        check_entry(bender_ssa_machine_i32_control, context, root, args,
                    1, 1, hits[i].expected, FE_DIVBYZERO);
        check_entry(bender_ssa_machine_i32, context, root, args,
                    1, 1, hits[i].expected, FE_DIVBYZERO);
    }

    const struct {
        double x, y, offset, expected;
        int raised;
        int32_t i32_requests;
    } misses[] = {
        {-0.0, -0.0, 0.0, -0.0, 0, 0},
        {-0.0, 0.0, 0.0, 0.0, 0, 0},
        {0.0, -0.0, 0.0, 0.0, 0, 0},
        {0.0, 0.0, -0.0, 0.0, 0, 0},
        {0.5, 0, 0, 0.5, 0, 0},
        {1, 0x1p-54, 0, 1, FE_INEXACT, 0},
        {0, 0, -0.25, 0.25, 0, 0},
        {2147483648.0, 0, 0, 2147483648.0, 0, 0},
        {-2147483649.0, 0, 0, -2147483649.0, 0, 0},
        {0, 0, 2147483648.0, -2147483648.0, 0, 0},
        {DBL_MAX, DBL_MAX, 0, INFINITY, FE_OVERFLOW | FE_INEXACT, 0},
        /* Overflow in the first caller add, even though the final answer fits. */
        {INT32_MAX, 1, 2, INT32_MAX, 0, 0},
        {INT32_MIN, -1, -2, INT32_MIN, 0, 0},
        /* Overflow in the private subtract, after the call poll. */
        {INT32_MAX, -1, -2, INT32_MAX, 0, 1},
        {INT32_MIN, 1, 2, INT32_MIN, 0, 1},
        {0, 0, INT32_MIN, 2147483648.0, 0, 1},
        /* The private result fits; only the caller's final add overflows. */
        {INT32_MAX - 1, 1, 0, 2147483648.0, 0, 1},
        {INT32_MIN + 1, -1, 0, -2147483649.0, 0, 1}
    };
    for (size_t i = 0; i < sizeof misses / sizeof *misses; ++i) {
        const Bender args[] = {bender_wrap_number(misses[i].x), bender_wrap_number(misses[i].y),
                               bender_wrap_number(misses[i].offset), token};
        int expected_flags = FE_DIVBYZERO | misses[i].raised;
        seed_flags();
        check_vm(root, args, misses[i].expected, expected_flags);
        check_entry(bender_ssa_machine_i32_control, context, root, args,
                    1, 1, misses[i].expected, expected_flags);
        check_entry(bender_ssa_machine_i32, context, root, args,
                    0, misses[i].i32_requests, misses[i].expected, expected_flags);
    }
}

static void check_refusals(const BenderSsaMachineContext *context, Bender root, Bender token,
                           Bender alternate) {
    Budget *budget = context->user;
    Bender args[] = {bender_wrap_number(6), bender_wrap_number(3), bender_wrap_number(2), alternate};
    check_entry(bender_ssa_machine_i32_control, context, root, args, 0, 0, 10, FE_DIVBYZERO);
    check_entry(bender_ssa_machine_i32, context, root, args, 0, 0, 10, FE_DIVBYZERO);
    args[3] = token;
    budget->limit = 0;
    check_entry(bender_ssa_machine_i32_control, context, root, args, 0, 1, 10, FE_DIVBYZERO);
    check_entry(bender_ssa_machine_i32, context, root, args, 0, 1, 10, FE_DIVBYZERO);

    /* The binary64 path raises new flags before the poll refuses the call. */
    args[0] = args[1] = bender_wrap_number(DBL_MAX);
    args[2] = bender_wrap_number(0);
    check_entry(bender_ssa_machine_i32_control, context, root, args, 0, 1, INFINITY,
                FE_DIVBYZERO | FE_OVERFLOW | FE_INEXACT);
    budget->limit = 1;
}

static Bender rooted_closure(BenderFuncDef *def) {
    assert(def->environments_length == 0);
    Bender closure = bender_wrap_function(bender_thunk(def));
    bender_gcroot(closure);
    return closure;
}

static void benchmark(const BenderSsaMachineContext *context, Bender root, Bender token,
                      unsigned long batches, unsigned long rounds) {
    const struct {
        const char *name;
        I32Entry *entry;
    } modes[] = {
        {"binary64", bender_ssa_machine_i32_control}, {"i32", bender_ssa_machine_i32}
    };
    const Bender inputs[][machine_argc] = {
        {bender_wrap_number(6), bender_wrap_number(3), bender_wrap_number(2), token},
        {bender_wrap_number(-6), bender_wrap_number(-3), bender_wrap_number(-2), token},
        {bender_wrap_number(5), bender_wrap_number(1), bender_wrap_number(2), token},
        {bender_wrap_number(-4), bender_wrap_number(1), bender_wrap_number(2), token}
    };
    Budget *budget = context->user;
    const size_t mode_count = sizeof modes / sizeof *modes;
    const size_t input_count = sizeof inputs / sizeof *inputs;
    for (unsigned long round = 0; round < rounds; ++round) {
        for (size_t m = 0; m < mode_count; ++m) {
            /* Alternate which variant runs first in this process. */
            size_t index = (m + round) % mode_count;
            double checksum = 0;
            clock_t start = clock();
            for (unsigned long i = 0; i < batches; ++i) {
                for (size_t j = 0; j < input_count; ++j) {
                    double out;
                    int32_t polls;
                    budget->last_request = 0;
                    assert(modes[index].entry(context, root, machine_argc, inputs[j], &out, &polls));
                    assert(polls == 1 && budget->last_request == 1);
                    checksum += out;
                }
            }
            clock_t end = clock();
            assert(start != (clock_t)-1 && end >= start);
            assert(checksum == (double)batches); /* Each batch: 10 - 10 + 5 - 4 = 1. */
            double seconds = (double)(end - start) / CLOCKS_PER_SEC;
            printf("%s round=%lu calls=%.0f cpu_ms=%.6f checksum=%.0f\n",
                   modes[index].name, round + 1, (double)input_count * batches, 1e3 * seconds, checksum);
        }
    }
}

static unsigned long count(const char *arg) {
    char *end;
    errno = 0;
    unsigned long value = strtoul(arg, &end, 10);
    if (*arg < '0' || *arg > '9' || *end || errno || value == 0 || value > 1000000000UL) return 0;
    return value;
}

int main(int argc, char **argv) {
    unsigned long batches = argc > 1 ? count(argv[1]) : 0;
    unsigned long rounds = argc > 2 ? count(argv[2]) : 3;
    if (argc > 3 || (argc > 1 && !batches) || !rounds) {
        fprintf(stderr, "usage: %s [benchmark-batches [rounds]]\n", argv[0]);
        return 1;
    }
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender root;
    assert(!bender_dostring(env, fixture, "machine-i32.ben", &root));
    bender_gcroot(root);
    BenderFunction *function = bender_unwrap_function(root);
    assert(function->def->defs_length == 1);
    Bender token = rooted_closure(function->def->defs[0]);
    Bender alternate = rooted_closure(function->def->defs[0]);
    assert(bender_unwrap_function(token) != bender_unwrap_function(alternate));
    bender_collect();

    const BenderFunction *verified[] = {function, bender_unwrap_function(token)};
    Budget budget = {1, 0};
    BenderSsaMachineContext context = {verified, 2, room, &budget};
    fenv_t saved;
    assert(!fegetenv(&saved) && !fesetround(FE_TONEAREST));
    check_numbers(&context, root, token);
    check_refusals(&context, root, token, alternate);
    puts("PASS private signed-i32 calls, bitwise results, checked overflow and fallback");
    if (batches) benchmark(&context, root, token, batches, rounds);
    assert(!fesetenv(&saved));
    bender_gcunroot(alternate);
    bender_gcunroot(token);
    bender_gcunroot(root);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}
