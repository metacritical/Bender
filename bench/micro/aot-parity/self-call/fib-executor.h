/* AI-authored scratch descriptor: not emitted or registered by production. */
#ifndef AOT_PARITY_FIB_EXECUTOR_H
#define AOT_PARITY_FIB_EXECUTOR_H

#include <bender.h>

typedef struct {
    unsigned entered, numeric, identity, pending, capacity, limit;
    unsigned entered_call[2], parked_call[2], refused_call[2];
} FibProbe;

extern const BenderNativeCode fib_code;
extern FibProbe fib_probe;

#endif
