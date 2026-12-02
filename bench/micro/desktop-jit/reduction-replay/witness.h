/* AI-authored test-only poll instrumentation; never linked into the pristine DSO. */
#ifndef REDUCTION_REPLAY_WITNESS_H
#define REDUCTION_REPLAY_WITNESS_H
#include <stdint.h>

enum Injection { INJECT_NONE, INJECT_LAST, INJECT_FULL };
typedef struct {
    uint64_t batches, credits, full, last_polls, rejects, injected;
    uint64_t retired_latches, edges;
} Witness;

void replay_arm(enum Injection injection);
Witness replay_witness(unsigned latch);
#endif
