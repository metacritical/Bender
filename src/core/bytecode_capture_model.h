/* AI-authored C1 diagnostic model. Private, not installed or a lowering ABI. */
#ifndef BENDER_BYTECODE_CAPTURE_MODEL_H
#define BENDER_BYTECODE_CAPTURE_MODEL_H
#ifndef BENDER_AMALG
#include <bender.h>
#endif
#define C1_CAPTURE_CELLS 8
#define C1_CAPTURE_WORDS 1024
#define C1_CAPTURE_WORK 4096
#define C1_CAPTURE_BYTES 65536

typedef enum {
    C1_DECLINED, C1_STABLE_BINDING
} BenderCaptureStatus;
typedef enum {
    C1_REASON_NONE, C1_REASON_INPUT, C1_REASON_LIMIT, C1_REASON_GRAPH,
    C1_REASON_NO_CAPTURE, C1_REASON_CONTEXT, C1_REASON_VERIFY,
    C1_REASON_SHAPE, C1_REASON_ENV, C1_REASON_WRITE, C1_REASON_ALIAS,
    C1_REASON_VALUE, C1_REASON_RETURN
} BenderCaptureReason;
typedef enum {
    C1_VALUE_UNKNOWN, C1_VALUE_NUMBER, C1_VALUE_BOOLEAN, C1_VALUE_NIL
} BenderCaptureValueKind;
typedef struct {
    int32_t slot, definition_pc, first_use_pc, use_count;
    BenderCaptureValueKind value_kind;
    uint64_t primitive_bits; /* double bits / Boolean 0 or 1 / nil 0; not Bender bits */
    int entry_parameter, deep_scalar;
} BenderCaptureCell;
typedef struct {
    int32_t child_id, pc, environment, slot, cell;
} BenderCaptureUse;
typedef struct {
    int32_t max_words, max_slots, max_cells, max_work;
    size_t max_bytes; /* fixed scan/result/child-local payload, not caller shadow reserve or RSS */
} BenderCaptureLimits;
typedef struct {
    BenderCaptureStatus status;
    BenderCaptureReason reason;
    int lowering_authority, may_return;
    int32_t closure_pc, cell_count, use_count, scanned_words, work;
    size_t accounted_bytes;
    BenderCaptureCell cells[C1_CAPTURE_CELLS];
    BenderCaptureUse uses[C1_CAPTURE_WORDS];
} BenderCaptureResult;
/* Caller supplies rooted finalized objects with real readable backing storage,
 * valid GC metadata (including readable closure_bitset extent ceil(slotcount/32)),
 * and exclusive single-threaded access: no host/debug writes.
 * No arbitrary-pointer validation or concurrency guarantee. Output must not alias
 * input storage. Result is a snapshot diagnostic, never an execution capability.
 * Limits may only narrow hard caps. NULL limits selects hard caps. No allocation
 * in the analysis; caller owns result and input root. An input shadow root is
 * balanced on all ordinary returns; caller must reserve its capacity if needed. */
void bender_capture_analyze(BenderFunction *factory, const BenderCaptureLimits *limits,
                            BenderCaptureResult *result);
#endif
