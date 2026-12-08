/* AI-authored Stage 2A smoke source. Link the ordinary Bender object and
 * unchanged CRA fixture, never the interposer. Run each mode in a fresh
 * process after review. Counts are calls, not pointer, byte, or OS accounting. */
#include <bender.h>
#include "../../src/core/arena.h"
#include "compact_record_arena.h"
#define CFP_WEAK_CONTROLS
#include "compact-footprint-interpose.h"

#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#if !defined(__APPLE__) || defined(NDEBUG) || defined(BENDER_LINALG_ANE) || \
        (defined(BENDER_ARRAY_CELLS) && BENDER_ARRAY_CELLS)
#error "Requires ordinary Darwin arena/array settings, assertions on, ANE off"
#endif

#define SYMBOL_NAME(name) [CFP_##name] = #name,
static const char *const symbols[] = {CFP_SYMBOLS(SYMBOL_NAME)};
#undef SYMBOL_NAME

enum { NPHASES = 4, SEMANTIC_FAILURE = 2, CONTROL_FAILURE = 3, COVERAGE_FAILURE = 4 };
static const char *const bender_phases[NPHASES] = {"init", "construct", "collect", "deinit"};
static const char *const cra_phases[NPHASES] = {"open", "create", "collect", "close"};

/* The caller must stop the epoch before reporting, even on semantic failure. */
#define SMOKE_CHECK(condition) do { if (!(condition)) { line = __LINE__; goto done; } } while (0)

static int equals_number(Bender value, double expected) {
    return bender_checktype(value, BENDER_NUMBER) && bender_unwrap_number(value) == expected;
}

static int smoke_bender(CfpSnapshot phases[NPHASES], int *semantic_line) {
    int line = 0, initialized = 0;
    stack_t before, after;
    /* This process must not inherit an alternate stack that hides init work. */
    if (sigaltstack(NULL, &before) || !(before.ss_flags & SS_DISABLE) || bender_arena_budget_used())
        return CONTROL_FAILURE;
    if (!cfp_arm()) return CONTROL_FAILURE;
    SMOKE_CHECK(bender_init() == 0);
    initialized = 1;
    /* Nonallocating budget witness for the default provider; not an OS
     * commitment or physical-memory measurement. */
    SMOKE_CHECK(bender_arena_budget_used() != 0);
    SMOKE_CHECK(cfp_snapshot(&phases[0], 0));

    BenderArray *array = bender_array(4);
    Bender array_root = bender_wrap_array(array);
    bender_gcroot(array_root);
    bender_array_push(array, bender_wrap_integer(17));
    Bender values[] = {bender_wrap_integer(23), bender_wrap_integer(42)};
    BenderTuple tuple = bender_tuple_n(values, 2);
    Bender tuple_root = bender_wrap_tuple(tuple);
    bender_gcroot(tuple_root);
    SMOKE_CHECK(cfp_snapshot(&phases[1], 0));
    bender_collect();
    SMOKE_CHECK(array->count == 1 && array->capacity == 4 && array->data &&
                equals_number(array->data[0], 17));
    SMOKE_CHECK(bender_tuple_length(tuple) == 2 && equals_number(tuple[0], 23) &&
                equals_number(tuple[1], 42));
    SMOKE_CHECK(bender_gcunroot(tuple_root) == 1 && bender_gcunroot(array_root) == 1);
    SMOKE_CHECK(cfp_snapshot(&phases[2], 0));

done:
    if (initialized) bender_deinit();
    if (!cfp_snapshot(&phases[3], 1)) return CONTROL_FAILURE;
    *semantic_line = line;
    if (line) return SEMANTIC_FAILURE;
    /* Runtime bookkeeping returned to baseline. The main-thread alt stack
     * survives deinit by design; don't free it or claim an allocator leak. */
    if (bender_arena_budget_used() || sigaltstack(NULL, &after) ||
            (after.ss_flags & SS_DISABLE) || !after.ss_sp || after.ss_size != 256U * 1024U)
        return CONTROL_FAILURE;
    return 0;
}

static int smoke_cra(CfpSnapshot phases[NPHASES], int *semantic_line) {
    const uint32_t owner = 77;
    int line = 0;
    uint64_t scalar = 0;
    CRARef ref = 0;
    if (!cfp_arm()) return CONTROL_FAILURE;
    CRA *a = cra_open(owner, (CRALimits){2, 4, 4, CRA_GENERATION_MAX});
    SMOKE_CHECK(a && cfp_snapshot(&phases[0], 0));
    SMOKE_CHECK(cra_new(a, owner, CRA_PAIR, 0, &ref) == CRA_OK && ref);
    SMOKE_CHECK(cra_set_scalar(a, owner, ref, 0, UINT64_C(17)) == CRA_OK);
    SMOKE_CHECK(cfp_snapshot(&phases[1], 0));
    SMOKE_CHECK(cra_collect(a, owner) == CRA_OK && cra_live(a, owner, ref));
    SMOKE_CHECK(cra_get_root(a, owner, CRA_STRONG, 0) == ref &&
                cra_get_scalar(a, owner, ref, 0, &scalar) == CRA_OK && scalar == UINT64_C(17));
    SMOKE_CHECK(cfp_snapshot(&phases[2], 0));

done:
    cra_close(a);
    if (!cfp_snapshot(&phases[3], 1)) return CONTROL_FAILURE;
    *semantic_line = line;
    return line ? SEMANTIC_FAILURE : 0;
}
#undef SMOKE_CHECK

static int range_allowed(size_t phase, size_t symbol) {
    if (symbol == CFP_mmap) return phase == 0;
    if (symbol == CFP_mprotect) return phase != 3;
    if (symbol == CFP_madvise) return phase != 0;
    if (symbol == CFP_munmap) return phase == 3;
    return symbol != CFP_posix_memalign && symbol != CFP_aligned_alloc;
}

static int report(const CfpSnapshot phases[NPHASES], int cra) {
    /* Bender: positive coverage only for calls forced by this smoke; an
     * unhit madvise (or fallback-only import) is not evidence of coverage.
     * CRA: allocations by site are deterministic for one rooted pair. */
    static const uint64_t minimum[NPHASES][CFP_SYMBOL_COUNT] = {
        {[CFP_malloc] = 1, [CFP_calloc] = 1, [CFP_realloc] = 1, [CFP_mmap] = 1, [CFP_mprotect] = 1},
        {[CFP_malloc] = 1}, {0}, {[CFP_free] = 1, [CFP_munmap] = 1},
    };
    static const uint64_t exact[NPHASES][CFP_SYMBOL_COUNT] = {
        {[CFP_calloc] = 1}, {[CFP_calloc] = 3}, {[CFP_calloc] = 1}, {[CFP_free] = 5},
    };
    const char *const *names = cra ? cra_phases : bender_phases;
    CfpSnapshot prev = {0};
    int valid = 1;
    for (size_t i = 0; i < NPHASES; ++i) {
        const CfpSnapshot *now = &phases[i];
        if (now->nested || now->foreign) valid = 0;
        printf("%s %s nested=%" PRIu64 " foreign=%" PRIu64, cra ? "cra" : "bender",
               names[i], now->nested, now->foreign);
        for (size_t j = 0; j < CFP_SYMBOL_COUNT; ++j) {
            uint64_t n = now->calls[j] - prev.calls[j];
            if (now->calls[j] < prev.calls[j] ||
                    (cra ? n != exact[i][j] : n < minimum[i][j] || (n && !range_allowed(i, j))))
                valid = 0;
            printf(" %s=%" PRIu64, symbols[j], n);
        }
        putchar('\n');
        prev = *now;
    }
    if (!cra && !prev.calls[CFP_madvise]) puts("bender madvise unexercised");
    if (!valid) fputs("Stage 2A runtime smoke refused: coverage or owner/reentry mismatch\n", stderr);
    return valid ? 0 : COVERAGE_FAILURE;
}

int main(int argc, char **argv) {
    if (argc != 2 || (strcmp(argv[1], "bender") && strcmp(argv[1], "cra"))) {
        fputs("Usage: test-compact-footprint-runtime-bindings bender|cra\n", stderr);
        return CONTROL_FAILURE;
    }
    if (!cfp_arm || !cfp_snapshot || !cfp_simulate_reentry) {
        fputs("Stage 2A missing inserted interposer controls\n", stderr);
        return CONTROL_FAILURE;
    }
    int cra = !strcmp(argv[1], "cra"), line = 0;
    CfpSnapshot phases[NPHASES] = {{0}};
    int status = cra ? smoke_cra(phases, &line) : smoke_bender(phases, &line);
    /* A failed stop might leave the hook armed; do not print on control failure. */
    if (status == CONTROL_FAILURE) return status;
    if (status) {
        fprintf(stderr, "Stage 2A runtime smoke failed (line %d)\n", line);
        return status;
    }
    return report(phases, cra);
}
