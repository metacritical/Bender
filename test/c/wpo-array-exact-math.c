/* Check the live identity guards and compare replay with the unregistered VM.
 * AI-authored by OpenAI GPT-6.2 Sol Fast. */
#include <assert.h>
#include <bender.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "state.h"

enum { MATH_COUNT = 6, DEST_COUNT = 8, SOURCE_COUNT = 2 };
static int identities[MATH_COUNT];
static int identity_count;

static int observe_identity(BenderCFunction function) {
    const int identity = bender_native_exact_math_cfun(function);
    assert(identity_count < MATH_COUNT);
    identities[identity_count++] = identity;
    return identity;
}

#define BENDER_WPO_UNBOXED_PROBE
#define bender_native_exact_math_cfun observe_identity
#include "native.c"
#undef bender_native_exact_math_cfun

typedef enum { DISJOINT, DST_ALIAS, AUDIT_ALIAS, OFFSET_OVERLAP } Alias;

typedef struct {
    Bender dst[DEST_COUNT];
    Bender src[SOURCE_COUNT];
    Bender audit[SOURCE_COUNT];
} Snapshot;

static Snapshot invoke(BenderFunction *caller, Alias alias) {
    const Bender input[] = {bender_wrap_number(6.25), bender_wrap_number(-2.5)};
    /* A source view shifted by one cell overlaps the floor store, so
     * subsequent reads can distinguish VM order from a stale snapshot. */
    const Bender initial[] = {
        input[0], alias == OFFSET_OVERLAP ? input[0] : input[1], input[1],
        bender_wrap_integer(0), bender_wrap_integer(0), bender_wrap_integer(0),
        bender_wrap_integer(11), bender_wrap_nil(),
    };
    BenderArray *dst = bender_array_n(initial, DEST_COUNT);
    const Bender dst_value = bender_wrap_array(dst);
    bender_gcroot(dst_value);
    const Bender audit_initial[] = {bender_wrap_integer(8), input[1]};
    BenderArray *audit = bender_array_n(audit_initial, SOURCE_COUNT);
    const Bender audit_value = bender_wrap_array(audit);
    bender_gcroot(audit_value);
    BenderArray *src = alias == DST_ALIAS ? dst :
                       alias == AUDIT_ALIAS ? audit : bender_array_n(input, SOURCE_COUNT);
    const Bender src_value = bender_wrap_array(src);
    const int owns_source = src != dst && src != audit;
    if (owns_source) bender_gcroot(src_value);
    Bender *const owned_data = src->data;
    if (alias == OFFSET_OVERLAP) src->data = dst->data + 1;

    const Bender args[] = {audit_value, src_value, dst_value};
    BenderFiber *fiber = bender_fiber(caller, 128, 3, args);
    assert(fiber);
    Bender result;
    assert(bender_continue(fiber, bender_wrap_nil(), &result) == BENDER_SIGNAL_OK);
    assert(bender_u64(result) == bender_u64(dst_value));
    assert(dst->count == DEST_COUNT && src->count == (src == dst ? DEST_COUNT : SOURCE_COUNT));
    assert(audit->count == SOURCE_COUNT && bender_unwrap_number(audit->data[0]) == 9.0);
    assert(bender_unwrap_number(dst->data[6]) == 12.0);
    Snapshot snapshot;
    memcpy(snapshot.dst, dst->data, sizeof snapshot.dst);
    memcpy(snapshot.src, src->data, sizeof snapshot.src);
    memcpy(snapshot.audit, audit->data, sizeof snapshot.audit);
    src->data = owned_data;
    if (owns_source) bender_gcunroot(src_value);
    bender_gcunroot(audit_value);
    bender_gcunroot(dst_value);
    return snapshot;
}

static void check_values(const Bender *actual, const Bender *expected, int count) {
    for (int i = 0; i < count; ++i)
        assert(bender_u64(actual[i]) == bender_u64(expected[i]));
}

static Snapshot run_case(BenderFunction *caller, Bender **slots, int replacement, Alias alias) {
    if (!replacement) return invoke(caller, alias);
    /* Replace a live pool entry with a different supported unary primitive;
     * checking the type or membership in the whitelist alone is insufficient. */
    Bender *slot = slots[replacement];
    const Bender original = *slot;
    *slot = *slots[replacement == 2 ? 3 : 2];
    const Snapshot result = invoke(caller, alias);
    *slot = original;
    return result;
}

int main(int argc, char **argv) {
    assert(argc == 2 && !bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender functions;
    assert(!bender_dostring(env, argv[1], "wpo-array-exact-math", &functions));
    bender_gcroot(functions);
    assert(bender_checktype(functions, BENDER_TUPLE));
    const BenderTuple defs = bender_unwrap_tuple(functions);
    assert(bender_tuple_length(defs) == 2);
    BenderFunction *caller = bender_unwrap_function(defs[0]);
    BenderFunction *leaf = bender_unwrap_function(defs[1]);
    Bender *slots[MATH_COUNT + 1] = {0};
    for (int i = 0; i < leaf->def->constants_length; ++i) {
        Bender *slot = leaf->def->constants + i;
        if (!bender_checktype(*slot, BENDER_CFUNCTION)) continue;
        const int identity = bender_native_exact_math_cfun(bender_unwrap_cfunction(*slot));
        assert(identity > 0 && identity <= MATH_COUNT && !slots[identity]);
        slots[identity] = slot;
    }
    for (int i = 1; i <= MATH_COUNT; ++i) assert(slots[i]);

    const struct {
        int replacement;
        Alias alias;
    } cases[] = {
        {0, DISJOINT}, {1, DISJOINT}, {2, DISJOINT}, {3, DISJOINT},
        {4, DISJOINT}, {5, DISJOINT}, {6, DISJOINT},
        {0, DST_ALIAS}, {0, AUDIT_ALIAS}, {0, OFFSET_OVERLAP},
    };
    enum { CASE_COUNT = sizeof cases / sizeof cases[0] };
    Snapshot oracle[CASE_COUNT];
    const int result_cells[] = {0, 1, 0, 2, 3, 4, 5};
    for (int i = 0; i < CASE_COUNT; ++i) {
        oracle[i] = run_case(caller, slots, cases[i].replacement, cases[i].alias);
        if (cases[i].replacement) {
            const int cell = result_cells[cases[i].replacement];
            assert(bender_u64(oracle[i].dst[cell]) != bender_u64(oracle[0].dst[cell]));
        }
    }
    assert(!identity_count && !nx_wpo_length_hits && !nx_wpo_write_hits);
    assert(bender_native_register(caller, &EXACT_CALLER_CODE));
    assert(bender_native_register(leaf, &EXACT_LEAF_CODE));

    for (int i = 0; i < CASE_COUNT; ++i) {
        const int replacement = cases[i].replacement;
        const Alias alias = cases[i].alias;
        const int commit = !replacement && alias == DISJOINT;
        const int checks = replacement ? replacement : (commit ? MATH_COUNT : 0);
        fprintf(stderr, "exact math: replacement=%d alias=%d\n", replacement, alias);
        identity_count = 0;
        const uint64_t length_before = nx_wpo_length_hits, writes_before = nx_wpo_write_hits;
        const Snapshot actual = run_case(caller, slots, replacement, alias);
        assert(nx_wpo_length_hits - length_before == (uint64_t)commit);
        assert(nx_wpo_write_hits - writes_before == (uint64_t)commit);
        assert(identity_count == checks);
        for (int j = 1; j <= checks; ++j) {
            const int expected = j == replacement ? (replacement == 2 ? 3 : 2) : j;
            assert(identities[j - 1] == expected);
        }
        check_values(actual.dst, oracle[i].dst, DEST_COUNT);
        check_values(actual.src, oracle[i].src, SOURCE_COUNT);
        check_values(actual.audit, oracle[i].audit, SOURCE_COUNT);
    }
    bender_deinit();
    puts("Exact array math: six live identity guards and writer/read-only alias replay matched VM");
    return 0;
}
