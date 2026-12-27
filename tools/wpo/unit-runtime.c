/* AI-authored instantiation of linked WPO compilation units. */
#include "unit-runtime.h"

#include <stdlib.h>

enum UnitStatus {
    UNIT_PENDING,
    UNIT_VISITING,
    UNIT_READY,
    UNIT_FAILED
};

typedef struct {
    enum UnitStatus status;
    BenderTuple exports;
    int32_t previous_root;
} UnitState;

typedef struct {
    int32_t unit;
    int32_t next_import;
} UnitFrame;

struct BenderUnits {
    uint64_t vm;
    const BenderUnitSpec *specs;
    int32_t count;
    BenderTable *registry;
    UnitState *states;
    UnitFrame *frames;
    Bender *import_args;
    int32_t newest_root;
    int busy;
};

static int valid_arg_count(int32_t count) {
    /* The public fiber call can allocate twice the argument stack size. */
    return count >= 0 && count <= INT32_MAX / 2 - BENDER_FRAME_SIZE &&
           (size_t) count <= SIZE_MAX / sizeof(Bender);
}

static int run_initializer(BenderUnits *units, int32_t unit) {
    const BenderUnitSpec *spec = &units->specs[unit];
    const uint8_t *image = (const uint8_t *) spec->image;
    size_t mark = bender_gcshadow_mark();
    BenderTryState guard;
    if (bender_try(&guard) != BENDER_SIGNAL_OK) {
        bender_restore(&guard);
        bender_gcshadow_pop_to(mark);
        return 1;
    }

    const uint8_t *next;
    Bender initializer = bender_unmarshal(image, spec->length, 0, units->registry, &next);
    int failed = 1;
    if (next == image + spec->length && bender_checktype(initializer, BENDER_FUNCTION)) {
        BenderFunction *function = bender_unwrap_function(initializer);
        const BenderFuncDef *def = function->def;
        if (def->arity == spec->import_count &&
                def->min_arity == def->arity && def->max_arity == def->arity &&
                !(def->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_STRUCTARG |
                                BENDER_FUNCDEF_FLAG_NAMEDARGS))) {
            for (int32_t i = 0; i < spec->import_count; i++) {
                BenderUnitImport import = spec->imports[i];
                units->import_args[i] = units->states[import.unit].exports[import.slot];
            }
            bender_gcshadow_push(initializer);
            Bender result;
            if (bender_pcall(function, spec->import_count, units->import_args, &result, NULL) ==
                    BENDER_SIGNAL_OK && bender_checktype(result, BENDER_TUPLE)) {
                BenderTuple exports = bender_unwrap_tuple(result);
                if (bender_tuple_length(exports) == spec->export_count) {
                    bender_gcroot(result);
                    units->states[unit].exports = exports;
                    units->states[unit].previous_root = units->newest_root;
                    units->newest_root = unit;
                    failed = 0;
                }
            }
        }
    }
    bender_restore(&guard);
    bender_gcshadow_pop_to(mark);
    return failed;
}

/* Walk dependencies in positional import order. Before opening the registry,
 * the same walk checks the entire graph without decoding or running images. */
static int walk_units(BenderUnits *units, int32_t unit) {
    UnitState *states = units->states;
    if (states[unit].status != UNIT_PENDING)
        return states[unit].status != UNIT_READY;

    UnitFrame *frames = units->frames;
    int32_t depth = 1;
    frames[0] = (UnitFrame) {unit, 0};
    states[unit].status = UNIT_VISITING;

    while (depth) {
        UnitFrame *frame = &frames[depth - 1];
        const BenderUnitSpec *spec = &units->specs[frame->unit];
        if (frame->next_import < spec->import_count) {
            int32_t dependency = spec->imports[frame->next_import++].unit;
            enum UnitStatus status = states[dependency].status;
            if (status == UNIT_VISITING || status == UNIT_FAILED) break;
            if (status == UNIT_PENDING) {
                frames[depth++] = (UnitFrame) {dependency, 0};
                states[dependency].status = UNIT_VISITING;
            }
        } else {
            if (units->registry && run_initializer(units, frame->unit)) break;
            states[frame->unit].status = UNIT_READY;
            depth--;
        }
    }
    if (!depth) return 0;

    /* A dependency or initializer failed. Every active ancestor depends on it;
     * previously completed units keep their exports and stay initialized. */
    while (depth) states[frames[--depth].unit].status = UNIT_FAILED;
    return 1;
}

BenderUnits *bender_units_new(BenderTable *env, const BenderUnitSpec *specs, int32_t count) {
    uint64_t vm = bender_vm_identity();
    if (!vm || !env || count < 0 || (count && !specs) ||
            (size_t) count > SIZE_MAX / sizeof(UnitState) ||
            (size_t) count > SIZE_MAX / sizeof(UnitFrame))
        return NULL;

    int32_t max_imports = 0;
    for (int32_t unit = 0; unit < count; unit++) {
        const BenderUnitSpec *spec = &specs[unit];
        if (!spec->image || !spec->length || spec->length > PTRDIFF_MAX ||
                spec->export_count < 0 || !valid_arg_count(spec->import_count) ||
                (spec->import_count && !spec->imports))
            return NULL;
        for (int32_t i = 0; i < spec->import_count; i++) {
            BenderUnitImport import = spec->imports[i];
            if (import.unit < 0 || import.unit >= count || import.slot < 0 ||
                    import.slot >= specs[import.unit].export_count)
                return NULL;
        }
        if (spec->import_count > max_imports) max_imports = spec->import_count;
    }

    BenderUnits *units = malloc(sizeof(*units));
    if (!units) return NULL;
    *units = (BenderUnits) {.vm = vm, .specs = specs, .count = count, .newest_root = -1};
    if (count) {
        units->states = calloc((size_t) count, sizeof(*units->states));
        units->frames = malloc((size_t) count * sizeof(*units->frames));
        if (!units->states || !units->frames) goto reject;
        for (int32_t unit = 0; unit < count; unit++)
            if (walk_units(units, unit)) goto reject;
        for (int32_t unit = 0; unit < count; unit++)
            units->states[unit].status = UNIT_PENDING;
    }
    if (max_imports) {
        units->import_args = malloc((size_t) max_imports * sizeof(*units->import_args));
        if (!units->import_args) goto reject;
    }

    /* env is borrowed only while constructing the lookup registry. */
    size_t mark = bender_gcshadow_mark();
    bender_gcshadow_push(bender_wrap_table(env));
    BenderTryState guard;
    if (bender_try(&guard) != BENDER_SIGNAL_OK) {
        bender_restore(&guard);
        bender_gcshadow_pop_to(mark);
        goto reject;
    }
    units->registry = bender_env_lookup(env);
    bender_gcroot(bender_wrap_table(units->registry));
    bender_restore(&guard);
    bender_gcshadow_pop_to(mark);
    return units;

reject:
    bender_units_free(units);
    return NULL;
}

static int can_use(BenderUnits *units, int32_t unit) {
    return units && unit >= 0 && unit < units->count &&
           units->vm == bender_vm_identity() && !units->busy;
}

int bender_units_init(BenderUnits *units, int32_t unit) {
    if (!can_use(units, unit)) return 1;
    units->busy = 1;
    int status = walk_units(units, unit);
    units->busy = 0;
    return status;
}

int bender_units_call(BenderUnits *units, int32_t unit, int32_t slot,
                      int32_t argc, const Bender *argv, Bender *out) {
    if (!can_use(units, unit) || slot < 0 || slot >= units->specs[unit].export_count ||
            !valid_arg_count(argc) || (argc && !argv) || !out)
        return 1;

    units->busy = 1;
    size_t mark = bender_gcshadow_mark();
    for (int32_t i = 0; i < argc; i++) bender_gcshadow_push(argv[i]);

    int status = 1;
    if (!walk_units(units, unit)) {
        Bender entry = units->states[unit].exports[slot];
        if (bender_checktype(entry, BENDER_FUNCTION)) {
            BenderTryState guard;
            if (bender_try(&guard) == BENDER_SIGNAL_OK) {
                Bender result;
                if (bender_pcall(bender_unwrap_function(entry), argc, argv, &result, NULL) ==
                        BENDER_SIGNAL_OK) {
                    *out = result;
                    status = 0;
                }
            }
            bender_restore(&guard);
        }
    }
    bender_gcshadow_pop_to(mark);
    units->busy = 0;
    return status;
}

void bender_units_free(BenderUnits *units) {
    if (!units || units->vm != bender_vm_identity() || units->busy) return;
    for (int32_t unit = units->newest_root; unit >= 0; unit = units->states[unit].previous_root)
        bender_gcunroot(bender_wrap_tuple(units->states[unit].exports));
    if (units->registry) bender_gcunroot(bender_wrap_table(units->registry));
    free(units->import_args);
    free(units->frames);
    free(units->states);
    free(units);
}
