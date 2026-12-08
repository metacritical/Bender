/* AI-authored synthetic policy checks: no dyld or allocator hook execution. */
#include "compact-footprint-alloc-ledger-model.h"
#include <assert.h>
#include <stdio.h>

#ifdef NDEBUG
#error "The synthetic checks require active assertions"
#endif

static CLT table, cap_table, phase_table;

static void admission(void) {
    assert(cfa_admit_owner(true, false) == 0);
    assert(cfa_admit_owner(false, false) == CFA_FOREIGN);
    assert(cfa_admit_owner(true, true) == CFA_NESTED);
    assert(cfa_admit_owner(false, true) == CFA_FOREIGN);

    assert(clt_alloc(&table, 1, 10));
    for (CFASymbol i = CFA_malloc; i <= CFA_aligned_alloc; ++i) {
        assert(cfa_admit_call(&table, true, i, 1) ==
               (i == CFA_calloc || i == CFA_free ? 0 : CFA_UNSUPPORTED));
        assert(cfa_admit_call(&table, false, i, 1) ==
               (i == CFA_free || i == CFA_realloc ? CFA_EXCLUDED_KEY : 0));
        assert(cfa_admit_call(&table, false, i, 2) == 0);
        assert(cfa_admit_call(&table, false, i, 0) == 0);
    }
    assert(table.current == 10 && table.live == 1 && table.allocations == 1);
}

static void outcomes(void) {
    size_t null_calls = 0;
    assert(cfa_observe_calloc(&table, 0, 1, 19) == CFA_OOM);
    assert(cfa_observe_calloc(&table, 0, SIZE_MAX, 2) == CFA_OVERFLOW);
    assert(cfa_observe_calloc(&table, 3, SIZE_MAX, 2) == CFA_OVERFLOW);
    assert(table.current == 10 && table.peak == 10 && table.live == 1 && table.allocations == 1);
    assert(cfa_observe_calloc(&table, 2, SIZE_MAX, 0) == 0);
    assert(clt_lookup(&table, 2, NULL) && table.current == 10 && table.live == 2);
    assert(cfa_observe_free(&table, &null_calls, 0) == 0 && null_calls == 1);
    assert(cfa_observe_free(&table, &null_calls, 2) == 0 && null_calls == 1);
    assert(table.live == 1 && table.retires == 1);
    null_calls = SIZE_MAX;
    assert(cfa_observe_free(&table, &null_calls, 0) == CFA_OVERFLOW && null_calls == SIZE_MAX);

    /* Unknown target identity is synthetic only; never call the real allocator. */
    assert(cfa_observe_free(&table, &null_calls, 5) == CFA_TABLE && table.fault == CLT_MISSING);
    assert(cfa_observe_calloc(&table, 5, 1, 300) == CFA_TABLE);
    assert(table.current == 10 && table.peak == 10 && table.live == 1 && table.allocations == 2 &&
           table.retires == 1 && clt_lookup(&table, 1, NULL));
}

static void capacity(void) {
    /* One per bucket until slot exhaustion; independent of address selection. */
    static unsigned char seen[CLT_BUCKETS];
    uintptr_t key = 1;
    for (; cap_table.live < CLT_SLOTS; ++key) {
        unsigned bucket = clt_bucket(key);
        if (seen[bucket]) continue;
        seen[bucket] = 1;
        assert(cfa_observe_calloc(&cap_table, key, 1, 1) == 0);
    }
    assert(cfa_observe_calloc(&cap_table, key, 1, 1) == CFA_TABLE);
    assert(cap_table.fault == CLT_SLOT_CAP && cap_table.live == CLT_SLOTS && cap_table.peak == CLT_SLOTS);
    for (unsigned i = 1; i < CLT_PHASES; ++i) assert(clt_next_phase(&phase_table));
    assert(!clt_next_phase(&phase_table) && phase_table.fault == CLT_PHASE_CAP);
    assert(cfa_observe_calloc(&phase_table, 1, 1, 1) == CFA_TABLE && !phase_table.live);
}

int main(void) {
    admission();
    outcomes();
    capacity();
    puts("cra-ledger-model: synthetic admission, outcomes, and bounded refusal PASS");
    return 0;
}
