/* AI-authored differential for the two portable-C emissions of one region. */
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

#include "machine-predicate-fixture.h"

typedef struct {
    int32_t limit;
    int32_t last_request;
} Budget;

typedef struct {
    const char *name;
    PredicateEntry *entry;
} Mode;

static const Mode modes[] = {
    {"control", bender_ssa_machine_predicate_control},
    {"predicates", bender_ssa_machine_predicates}
};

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

static double vm(Bender root, const Bender *args) {
    Bender out;
    /* The original entry gets only its source arguments and constructs its own child. */
    assert(bender_pcall(bender_unwrap_function(root), 3, args, &out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_checktype(out, BENDER_NUMBER));
    return bender_unwrap_number(out);
}

static Bender rooted_closure(BenderFuncDef *def) {
    assert(def->environments_length == 0);
    Bender closure = bender_wrap_function(bender_thunk(def));
    bender_gcroot(closure);
    return closure;
}

enum Choice { choose_false, choose_true, choose_nil, choose_zero };

static void check_hits(const BenderSsaMachineContext *context, Bender root, Bender token) {
    const Bender choices[] = {
        bender_wrap_false(), bender_wrap_true(), bender_wrap_nil(), bender_wrap_number(0)
    };
    const struct {
        enum Choice choice;
        double x, y, result;
        int flags;
    } cases[] = {
        {choose_true,   2,        12,          4,                   0}, /* < true */
        {choose_true,   7,        12,        -12,                   0}, /* < false */
        {choose_false,  6,        36,         12,                   0}, /* == true */
        {choose_nil,    2,        15,        -15,                   0}, /* == false */
        {choose_false,  7,        -9,         -3,                   0}, /* Boolean literal */
        {choose_zero,  -0.0,      -0.0,        0.0,                 0}, /* numeric zero is truthy */
        {choose_nil,    0.0,      -0.0,       -0.0,                 0},
        {choose_true,   0,         1,          0x1.5555555555555p-2, FE_INEXACT},
        {choose_true,   0x1p-537,  0,         -0.0,                 0},
        {choose_true,   DBL_MAX,   2,         -2,                   FE_OVERFLOW | FE_INEXACT},
        {choose_false,  DBL_MAX,   INFINITY,   INFINITY,            FE_OVERFLOW | FE_INEXACT},
        {choose_true,   INFINITY,  INFINITY,  -INFINITY,            0}
    };
    Budget *budget = context->user;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        Bender args[] = {choices[cases[i].choice], bender_wrap_number(cases[i].x),
                         bender_wrap_number(cases[i].y), token};
        seed_flags();
        double expected = vm(root, args);
        int expected_flags = fetestexcept(FE_ALL_EXCEPT);
        assert(bits(expected) == bits(cases[i].result));
        assert(expected_flags == (FE_DIVBYZERO | cases[i].flags));
        for (size_t m = 0; m < sizeof modes / sizeof *modes; ++m) {
            double out = 42;
            int32_t polls = -1;
            budget->last_request = 0;
            seed_flags();
            assert(modes[m].entry(context, root, 4, args, &out, &polls));
            assert(bits(out) == bits(expected));
            assert(polls == 1 && budget->last_request == 1);
            assert(fetestexcept(FE_ALL_EXCEPT) == expected_flags);
        }
    }
}

static void check_fallback(const BenderSsaMachineContext *context, Bender root,
                           const Bender *args, int expected_request, double result, int required_flags) {
    Budget *budget = context->user;
    seed_flags();
    assert(bits(vm(root, args)) == bits(result));
    int expected_flags = fetestexcept(FE_ALL_EXCEPT);
    assert((expected_flags & required_flags) == required_flags);
    for (size_t m = 0; m < sizeof modes / sizeof *modes; ++m) {
        double out = -0.0;
        int32_t polls = -1;
        budget->last_request = 0;
        seed_flags();
        assert(!modes[m].entry(context, root, 4, args, &out, &polls));
        assert(bits(out) == bits(-0.0) && polls == -1);
        assert(budget->last_request == expected_request);
        assert(fetestexcept(FE_ALL_EXCEPT) == FE_DIVBYZERO);
        /* Replay after the miss, with the original arguments and FP flags. */
        assert(bits(vm(root, args)) == bits(result));
        assert(fetestexcept(FE_ALL_EXCEPT) == expected_flags);
    }
}

static void benchmark(const BenderSsaMachineContext *context, Bender root, Bender token,
                      unsigned long batches, unsigned long rounds) {
    const Bender inputs[][4] = {
        {bender_wrap_true(),  bender_wrap_number(2), bender_wrap_number(12), token},
        {bender_wrap_true(),  bender_wrap_number(7), bender_wrap_number(12), token},
        {bender_wrap_nil(),   bender_wrap_number(6), bender_wrap_number(36), token},
        {bender_wrap_false(), bender_wrap_number(7), bender_wrap_number(-9), token}
    };
    Budget *budget = context->user;
    const size_t mode_count = sizeof modes / sizeof *modes;
    for (unsigned long round = 0; round < rounds; ++round) {
        /* Alternate timing order across rounds in the same process. */
        for (size_t m = 0; m < mode_count; ++m) {
            const Mode *mode = &modes[(m + round) % mode_count];
            double checksum = 0;
            clock_t start = clock();
            for (unsigned long i = 0; i < batches; ++i) {
                for (size_t j = 0; j < sizeof inputs / sizeof *inputs; ++j) {
                    double out;
                    int32_t polls;
                    budget->last_request = 0;
                    assert(mode->entry(context, root, 4, inputs[j], &out, &polls));
                    assert(polls == 1);
                    checksum += out;
                }
            }
            clock_t end = clock();
            assert(start != (clock_t)-1 && end >= start);
            assert(checksum == (double)batches); /* Each batch: 4 - 12 + 12 - 3 = 1. */
            double calls = 4.0 * batches;
            double seconds = (double)(end - start) / CLOCKS_PER_SEC;
            printf("%s round=%lu calls=%.0f cpu_ms=%.6f checksum=%.0f\n",
                   mode->name, round + 1, calls, 1e3 * seconds, checksum);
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
    assert(!bender_dostring(env, fixture, "machine-predicates.ben", &root));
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
    check_hits(&context, root, token);

    Bender args[] = {bender_wrap_true(), bender_wrap_number(DBL_MAX),
                     bender_wrap_number(2), alternate};
    /* Overflow happens before the call; a same-definition token must refuse
     * before polling, and a poll refusal must also roll the overflow back. */
    check_fallback(&context, root, args, 0, -2, FE_OVERFLOW | FE_INEXACT);
    args[3] = token;
    budget.limit = 0;
    check_fallback(&context, root, args, 1, -2, FE_OVERFLOW | FE_INEXACT);
    budget.limit = 1;

    args[1] = bender_wrap_number(NAN);
    check_fallback(&context, root, args, 0, -2, 0);
    assert(!fesetenv(&saved));
    puts("PASS private Boolean calls, bitwise results, FP status and fallback");
    if (batches) benchmark(&context, root, token, batches, rounds);
    bender_gcunroot(alternate);
    bender_gcunroot(token);
    bender_gcunroot(root);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();
    return 0;
}
