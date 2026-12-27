/* AI-authored host regression using real unit restoration and a mock executor. */
#include "stage2-host.h"
#include "unit-runtime.h"

#include <assert.h>
#include <string.h>

#define KERNEL "(fn [xs members work] 41)"

static enum {
    MATCH, DISABLED, BAD_ABI, STALE, CAPTURED_DESCRIPTOR, NO_FACTORY, BAD_ENTRY, BAD_KERNEL
} mode;
static BenderUnitSpec spec = {.export_count = 1};
static BenderNativeCode descriptor;
static uint64_t entries, ops;
static int factory_calls;

BenderUnits *bender_optimizer_new(BenderTable *env) {
    factory_calls++;
    return mode == NO_FACTORY ? NULL : bender_units_new(env, &spec, 1);
}

const BenderNativeCode *bender_optimizer_code(void) {
    assert(mode != DISABLED && mode != BAD_ABI);
    return &descriptor;
}

BenderBuildConfig bender_optimizer_config(void) {
    assert(mode != DISABLED);
    BenderBuildConfig config = bender_config_current();
    if (mode == BAD_ABI) config.patch ^= 1;
    return config;
}

uint64_t bender_optimizer_entries(void) {
    return entries;
}

uint64_t bender_optimizer_ops(void) {
    return ops;
}

static BenderNativeStep execute(BenderFiber *fiber, BenderFuncDef *def, uint32_t **pc) {
    assert(mode == MATCH && *pc == def->bytecode);
    entries++;
    fiber->data[fiber->frame + 3] = bender_wrap_integer(41);
    ops++;
    ++*pc;
    return BENDER_NATIVE_VM;
}

static Bender with_root(BenderTable *env, const char *source) {
    Bender out;
    assert(!bender_dostring(env, source, "wpo-stage2-host.ben", &out));
    assert(bender_checktype(out, BENDER_FUNCTION));
    bender_gcroot(out);
    return out;
}

static Bender build_fixture(BenderTable *env, BenderFunction *live) {
    static const uint32_t words[] = {JOP_LOAD_INTEGER | (3u << 8) | (41u << 16), JOP_RETURN | (3u << 8)};
    static const uint32_t stale[] = {JOP_LOAD_INTEGER | (3u << 8) | (42u << 16), JOP_RETURN | (3u << 8)};
    static const uint64_t mask[] = {1};
    descriptor = (BenderNativeCode) {
        .execute = execute, .words = mode == STALE ? stale : words,
        .length = 2, .slotcount = 4, .arity = 3, .min_arity = 3, .max_arity = 3,
        .flags = live->def->flags, .region_mask = mask, .region_mask_words = 1,
        .known_capture_mask = mode == CAPTURED_DESCRIPTOR ? mask : NULL,
    };
    if (mode == MATCH) assert(bender_native_matches(live->def, &descriptor));

    const char *source = "(fn [] [(fn [] " KERNEL ")])";
    if (mode == BAD_ENTRY) source = "(fn [] [(fn [] (error :entry-failed))])";
    if (mode == BAD_KERNEL) source = "(fn [] [(fn [] (let [x 41] (fn [a b c] x)))])";
    Bender initializer = with_root(env, source);
    BenderBuffer *image = bender_buffer(0);
    bender_gcroot(bender_wrap_buffer(image));
    bender_marshal(image, initializer, NULL, 0);
    spec.image = image->data;
    spec.length = image->count;
    bender_gcunroot(initializer);
    return bender_wrap_buffer(image);
}

static void call_kernel(Bender kernel) {
    Bender args[] = {bender_wrap_nil(), bender_wrap_nil(), bender_wrap_nil()};
    Bender out;
    assert(bender_pcall(bender_unwrap_function(kernel), 3, args, &out, NULL) == BENDER_SIGNAL_OK);
    assert(bender_unwrap_integer(out) == 41);
}

int main(int argc, char **argv) {
    const char *modes[] = {
        "match", "disabled", "bad-abi", "stale", "captured-descriptor",
        "no-factory", "bad-entry", "bad-kernel"
    };
    assert(argc == 2);
    size_t index = 0;
    while (index < sizeof(modes) / sizeof(*modes) && strcmp(modes[index], argv[1])) index++;
    assert(index < sizeof(modes) / sizeof(*modes));
    mode = index;

    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    Bender live = with_root(env, KERNEL);
    BenderFunction *fn = bender_unwrap_function(live);
    Bender image = build_fixture(env, fn);
    bender_stage2_start(env);
    bender_stage2_start(env);
    assert(factory_calls == 1);
    bender_gcunroot(image);
    bender_collect();

    Bender hook, kernel;
    assert(bender_resolve(env, bender_csymbol("wpo/stage2-attach"), &hook) == BENDER_BINDING_DEF);
    assert(bender_checktype(hook, BENDER_CFUNCTION));
    BenderCFunction attach = bender_unwrap_cfunction(hook);
    if (mode == NO_FACTORY || mode == BAD_ENTRY || mode == BAD_KERNEL) {
        assert(bender_resolve(env, bender_csymbol("wpo/stage2-kernel"), &kernel) == BENDER_BINDING_NONE);
    } else {
        assert(bender_resolve(env, bender_csymbol("wpo/stage2-kernel"), &kernel) == BENDER_BINDING_DEF);
        assert(bender_checktype(kernel, BENDER_FUNCTION));
        BenderFunction *restored = bender_unwrap_function(kernel);
        assert(restored != fn && restored->def != fn->def);
        assert(restored->def->native_code == (mode == MATCH ? &descriptor : NULL));
        call_kernel(kernel);
    }

    /* Executing a matching live function does not lazily attach the descriptor. */
    call_kernel(live);
    assert(!fn->def->native_code && entries == (mode == MATCH ? 1 : 0));
    assert(bender_truthy(attach(1, &live)) == (mode == MATCH));
    assert(bender_truthy(attach(1, &live)) == (mode == MATCH));
    assert(fn->def->native_code == (mode == MATCH ? &descriptor : NULL));
    call_kernel(live);
    assert(entries == (mode == MATCH ? 2 : 0) && ops == entries);

    Bender different = with_root(env, "(fn [xs members work] 42)");
    Bender captured = with_root(env, "(let [x 41] (fn [a b c] x))");
    assert(bender_unwrap_function(captured)->def->environments_length > 0);
    assert(!bender_truthy(attach(1, &different)));
    assert(!bender_truthy(attach(1, &captured)));
    if (mode == MATCH) {
        static BenderNativeCode other;
        other = descriptor;
        Bender claimed = with_root(env, KERNEL);
        BenderFunction *claimed_fn = bender_unwrap_function(claimed);
        assert(bender_native_register(claimed_fn, &other));
        assert(!bender_truthy(attach(1, &claimed)));
        assert(claimed_fn->def->native_code == &other);
    }
    bender_stage2_stop();
    bender_stage2_stop();
    assert(!bender_truthy(attach(1, &live)));
    bender_deinit();
    return 0;
}
