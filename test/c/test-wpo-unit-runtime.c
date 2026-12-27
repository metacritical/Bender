/* AI-authored unit runtime tests. Images are built from these fixtures. */
#include "unit-runtime.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {ENTRY, LEFT, RIGHT, BASE, UNUSED, UNIT_COUNT};

static int effects[16];
static size_t effect_count;
static int finalized;
static BenderUnits *reenter;

static int finalize_tracked(void *data, size_t size) {
    (void) data;
    assert(size == sizeof(int32_t));
    finalized++;
    return 0;
}

static const BenderAbstractType tracked_type = {
    .name = "test-wpo-tracked",
    .gc = finalize_tracked,
};

static Bender mark_effect(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    assert(effect_count < sizeof(effects) / sizeof(*effects));
    effects[effect_count++] = bender_getinteger(argv, 0);
    if (reenter) {
        Bender out;
        assert(bender_units_init(reenter, UNUSED));
        assert(bender_units_call(reenter, LEFT, 0, 0, NULL, &out));
        bender_units_free(reenter);
    }
    bender_collect();
    return bender_wrap_nil();
}

static Bender tracked(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    int32_t value = bender_getinteger(argv, 0);
    void *data = bender_abstract(&tracked_type, sizeof(value));
    memcpy(data, &value, sizeof(value));
    return bender_wrap_abstract(data);
}

static Bender tracked_value(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    const void *data = bender_getabstract(argv, 0, &tracked_type);
    int32_t value;
    memcpy(&value, data, sizeof(value));
    return bender_wrap_integer(value);
}

static BenderTable *fixture_env(void) {
    static const BenderReg functions[] = {
        {"mark-effect", mark_effect, NULL},
        {"tracked", tracked, NULL},
        {"tracked-value", tracked_value, NULL},
        {NULL, NULL, NULL},
    };
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    bender_cfuns(env, NULL, functions);
    return env;
}

static BenderTable *reverse_registry(BenderTable *env) {
    BenderTable *lookup = bender_env_lookup(env);
    bender_gcroot(bender_wrap_table(lookup));
    BenderTable *reverse = bender_table(lookup->count);
    bender_gcroot(bender_wrap_table(reverse));
    for (int32_t i = 0; i < lookup->capacity; i++) {
        BenderKV kv = lookup->data[i];
        if (bender_checktype(kv.key, BENDER_SYMBOL))
            bender_table_put(reverse, kv.value, kv.key);
    }
    bender_gcunroot(bender_wrap_table(lookup));
    return reverse;
}

static void build_image(BenderTable *env, BenderTable *reverse,
                        BenderUnitSpec *spec, const char *source) {
    Bender function;
    assert(!bender_dostring(env, source, "wpo-unit-fixture.ben", &function));
    assert(bender_checktype(function, BENDER_FUNCTION));
    bender_gcroot(function);
    BenderBuffer *buffer = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(buffer));
    bender_marshal(buffer, function, reverse, 0);
    spec->length = (size_t) buffer->count;
    unsigned char *bytes = malloc(spec->length + 1);
    assert(bytes);
    memcpy(bytes, buffer->data, spec->length);
    bytes[spec->length] = 0; /* Available for the trailing-byte rejection test. */
    spec->image = bytes;
    bender_gcunroot(bender_wrap_buffer(buffer));
    bender_gcunroot(function);
}

static void expect_effects(const int *expected, size_t count) {
    assert(effect_count == count);
    assert(!memcmp(effects, expected, count * sizeof(*effects)));
}

static void reject_graphs(BenderTable *env, const BenderUnitSpec *specs) {
    BenderUnitSpec bad[UNIT_COUNT];
    memcpy(bad, specs, sizeof(bad));
    const BenderUnitImport self = {UNUSED, 0};
    bad[UNUSED].export_count = 1;
    bad[UNUSED].import_count = 1;
    bad[UNUSED].imports = &self;
    assert(!bender_units_new(env, bad, UNIT_COUNT));

    const BenderUnitImport back_edge = {ENTRY, 0};
    bad[BASE].import_count = 1;
    bad[BASE].imports = &back_edge;
    bad[UNUSED] = specs[UNUSED];
    assert(!bender_units_new(env, bad, UNIT_COUNT));

    const BenderUnitImport bad_edges[] = {{UNIT_COUNT, 0}, {-1, 0}, {BASE, -1}, {BASE, 2}};
    for (size_t i = 0; i < sizeof(bad_edges) / sizeof(*bad_edges); i++) {
        bad[BASE].imports = &bad_edges[i];
        assert(!bender_units_new(env, bad, UNIT_COUNT));
    }
    bad[BASE].imports = NULL;
    assert(!bender_units_new(env, bad, UNIT_COUNT));
    bad[BASE] = specs[BASE];
    bad[UNUSED].length = 0;
    assert(!bender_units_new(env, bad, UNIT_COUNT));
    assert(!effect_count);
}

static void run_instance(BenderTable *env, const BenderUnitSpec *specs) {
    BenderUnits *units = bender_units_new(env, specs, UNIT_COUNT);
    assert(units && !effect_count);
    Bender out = bender_wrap_integer(99);
    assert(bender_units_call(units, ENTRY, 2, 0, NULL, &out));
    assert(bender_units_call(units, ENTRY, 0, 1, NULL, &out));
    assert(bender_units_init(units, -1) && bender_units_init(units, UNIT_COUNT));
    assert(bender_unwrap_integer(out) == 99 && !effect_count);

    /* The first call initializes the diamond and preserves its caller's
     * otherwise unrooted argument across collections in the initializers. */
    int initial_finalized = finalized;
    Bender value = bender_wrap_integer(27);
    Bender argument = tracked(1, &value);
    reenter = units;
    assert(!bender_units_call(units, ENTRY, 0, 1, &argument, &out));
    reenter = NULL;
    assert(bender_unwrap_integer(out) == 66);
    expect_effects((int[]) {1, 2, 3, 4}, 4);
    assert(finalized == initial_finalized);

    bender_collect();
    assert(finalized == initial_finalized + 1);
    assert(!bender_units_init(units, ENTRY) && !bender_units_init(units, BASE));
    assert(!bender_units_call(units, LEFT, 0, 0, NULL, &out));
    assert(bender_unwrap_integer(out) == 22);
    argument = bender_ckeywordv("fail");
    assert(bender_units_call(units, ENTRY, 0, 1, &argument, &out));
    assert(bender_units_call(units, ENTRY, 0, 0, NULL, &out));
    assert(bender_units_call(units, ENTRY, 1, 0, NULL, &out));
    assert(bender_unwrap_integer(out) == 22);
    expect_effects((int[]) {1, 2, 3, 4}, 4);
    assert(!bender_units_call(units, LEFT, 0, 0, NULL, &out));
    assert(bender_unwrap_integer(out) == 22);

    bender_units_free(units);
    bender_collect();
    assert(finalized == initial_finalized + 2);
}

static void run_failure(BenderTable *env, const BenderUnitSpec *specs, BenderUnitSpec failure) {
    BenderUnitSpec bad[UNIT_COUNT];
    memcpy(bad, specs, sizeof(bad));
    bad[RIGHT] = failure;
    effect_count = 0;

    BenderUnits *units = bender_units_new(env, bad, UNIT_COUNT);
    assert(units);
    assert(bender_units_init(units, ENTRY));
    assert(bender_units_init(units, ENTRY) && bender_units_init(units, RIGHT));
    assert(!bender_units_init(units, LEFT) && !bender_units_init(units, UNUSED));
    expect_effects((int[]) {1, 2, 9, 5}, 4);
    bender_units_free(units);
    bender_collect();
}

static void reject_image(BenderTable *env, const BenderUnitSpec *spec, int effect) {
    effect_count = 0;
    BenderUnits *units = bender_units_new(env, spec, 1);
    assert(units);
    assert(bender_units_init(units, 0) && bender_units_init(units, 0));
    expect_effects(&effect, effect ? 1 : 0);
    bender_units_free(units);
}

int main(void) {
    assert(!bender_init());
    BenderTable *env = fixture_env();
    BenderTable *reverse = reverse_registry(env);
    static const BenderUnitImport entry_imports[] = {{LEFT, 0}, {RIGHT, 0}};
    static const BenderUnitImport left_imports[] = {{BASE, 0}, {BASE, 1}};
    static const BenderUnitImport right_imports[] = {{BASE, 1}};
    BenderUnitSpec specs[UNIT_COUNT] = {
        [ENTRY] = {.imports = entry_imports, .import_count = 2, .export_count = 2},
        [LEFT] = {.imports = left_imports, .import_count = 2, .export_count = 1},
        [RIGHT] = {.imports = right_imports, .import_count = 1, .export_count = 1},
        [BASE] = {.export_count = 2},
    };
    build_image(env, reverse, &specs[ENTRY],
                "(fn [left right] (mark-effect 4)"
                "  (tuple (fn [arg] (if (= :fail arg) (error \"entry failed\")"
                "                     (+ (left) right (tracked-value arg)))) nil))");
    build_image(env, reverse, &specs[LEFT],
                "(fn [value k] (mark-effect 2) (tuple (fn [] (+ (tracked-value value) k))))");
    build_image(env, reverse, &specs[RIGHT], "(fn [k] (mark-effect 3) (tuple k))");
    build_image(env, reverse, &specs[BASE], "(fn [] (mark-effect 1) (tuple (tracked 5) 17))");
    build_image(env, reverse, &specs[UNUSED], "(fn [] (mark-effect 5) (tuple))");

    BenderUnitSpec failure = {.export_count = 1};
    build_image(env, reverse, &failure, "(fn [] (mark-effect 9) (error \"initializer failed\"))");
    BenderUnitSpec vararg = {.export_count = 1};
    build_image(env, reverse, &vararg, "(fn [& args] (mark-effect 8) (tuple args))");
    BenderUnitSpec yielding = {.export_count = 1};
    build_image(env, reverse, &yielding,
                "(fn [] (mark-effect 7) (yield :paused) (mark-effect 8) (tuple 1))");
    bender_gcunroot(bender_wrap_table(reverse));

    reject_graphs(env, specs);
    run_instance(env, specs);
    run_failure(env, specs, failure);

    BenderUnitSpec bad = specs[BASE];
    bad.export_count = 1;
    reject_image(env, &bad, 1); /* Wrong export count after initializer effects. */
    bad = specs[UNUSED];
    bad.length++;
    reject_image(env, &bad, 0); /* Trailing bytes. */
    bad.length = 1;
    reject_image(env, &bad, 0); /* Truncated function. */
    bad = specs[RIGHT];
    bad.import_count = 0;
    reject_image(env, &bad, 0); /* Wrong fixed arity. */
    reject_image(env, &vararg, 0);
    reject_image(env, &yielding, 7);

    BenderUnits *empty = bender_units_new(env, NULL, 0);
    assert(empty && bender_units_init(empty, 0));
    bender_units_free(empty);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();

    /* Reuse the same descriptors with a fresh owning VM and registry. */
    assert(!bender_init());
    env = fixture_env();
    effect_count = 0;
    run_instance(env, specs);
    bender_gcunroot(bender_wrap_table(env));
    bender_deinit();

    for (int32_t i = 0; i < UNIT_COUNT; i++) free((void *) specs[i].image);
    free((void *) failure.image);
    free((void *) vararg.image);
    free((void *) yielding.image);
    puts("WPO unit runtime: passed");
    return 0;
}
