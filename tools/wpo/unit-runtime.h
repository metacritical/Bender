/* AI-authored runtime interface for linked WPO compilation units. */
#ifndef BENDER_WPO_UNIT_RUNTIME_H
#define BENDER_WPO_UNIT_RUNTIME_H

#include <bender.h>

typedef struct {
    int32_t unit;
    int32_t slot;
} BenderUnitImport;

typedef struct {
    const unsigned char *image;
    size_t length;
    const BenderUnitImport *imports;
    int32_t import_count;
    int32_t export_count;
} BenderUnitSpec;

typedef struct BenderUnits BenderUnits;

/* Construct an instance in the current VM with bender_env_lookup(env).
 * Specs, images and imports are borrowed and must remain immutable until free.
 * Images are trusted marshalled fixed-arity functions: one positional argument
 * per import, returning a tuple of export_count values. The entire descriptor
 * graph is checked here; images are decoded lazily. NULL means failure.
 * Use and dispose of the instance in its owning VM, before bender_deinit().
 * Operations on the same instance cannot be reentered from a VM callback. */
BenderUnits *bender_units_new(BenderTable *env, const BenderUnitSpec *specs, int32_t count);

/* Initialize the requested unit and its dependencies in import order, at most
 * once per instance. Returns zero on success. A non-OK VM signal is a failure;
 * initialization failure is sticky for this instance. */
int bender_units_init(BenderUnits *units, int32_t unit);

/* Ensure initialization, then call the BENDER_FUNCTION at the given slot.
 * Returns zero and writes *out only on success. An entry's failure or yield
 * does not change initialization state, and the call cannot be resumed.
 * Root a returned GC value before further VM work. */
int bender_units_call(BenderUnits *units, int32_t unit, int32_t slot,
                      int32_t argc, const Bender *argv, Bender *out);

void bender_units_free(BenderUnits *units);

#endif
