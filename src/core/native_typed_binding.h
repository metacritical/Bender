/* AI-authored, analysis-only copied-value model. Not a live binding API.
 * This is deliberately absent from runtime build lists and executor paths.
 * Equal modeled values are not identity, verification, or authorization.
 */
#ifndef BENDER_NATIVE_TYPED_BINDING_H
#define BENDER_NATIVE_TYPED_BINDING_H
#include <stdint.h>

#define BENDER_TB_WORD_LIMIT 64u
#define BENDER_TB_CONSTANT_LIMIT 16u
#define BENDER_TB_ENV_LIMIT 16u
#define BENDER_TB_MASK_LIMIT 8u

/* Bits are canonical test data, not Bender's in-memory value representation. */
typedef struct {
    uint32_t kind; /* 1=nil, 2=boolean, 3=number; all others refused */
    uint64_t bits; /* nil: 0, boolean: 0 or 1, number: exact binary64 bits */
} BenderTypedBindingConstantModel;

typedef struct {
    uint32_t schema; /* only 1 is modeled */
    uint32_t profile; /* opaque test profile identifier; zero is unsupported */
    uint32_t flags, slotcount, arity, min_arity, max_arity;
    uint32_t word_count, constant_count, env_count, mask_bytes;
    /* Any nonzero value marks unsupported structure, including opaque values,
       children, named args, closure bits, and unmodeled verifier inputs. */
    uint32_t unsupported;
    uint32_t words[BENDER_TB_WORD_LIMIT];
    BenderTypedBindingConstantModel constants[BENDER_TB_CONSTANT_LIMIT];
    int32_t environments[BENDER_TB_ENV_LIMIT];
    uint8_t mask[BENDER_TB_MASK_LIMIT];
} BenderTypedBindingModel;

/* Inspection values are not booleans: both DIFFERENT and MODEL_EQUAL are
 * nonzero, and neither is permission to execute. */
typedef enum {
    BENDER_TB_REFUSED = 0,
    BENDER_TB_DIFFERENT = 1,
    BENDER_TB_MODEL_EQUAL = 2
} BenderTypedBindingInspection;

/* Both arguments must be valid stable copied model objects for the call.
 * This result must never control executor selection or authorization. */
BenderTypedBindingInspection bender_typed_binding_inspect_models(
    const BenderTypedBindingModel *a, const BenderTypedBindingModel *b);

/* Hard-deny placeholder. Arguments are ignored, even on exact model equality. */
int bender_native_typed_binding_authorizes(const BenderTypedBindingModel *a,
                                           const BenderTypedBindingModel *b);
#endif
