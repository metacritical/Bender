/* AI-authored private static-image contract. No public ABI or wire changes. */
#ifndef BENDER_NATIVE_FIB_FRAME_H
#define BENDER_NATIVE_FIB_FRAME_H

/* The initial experiment certifies only Apple arm64 Clang, NaN-boxed,
 * computed-goto, preemptive builds without debug/observer instrumentation. */
#if defined(BENDER_NATIVE_EXECUTORS) && defined(__APPLE__) && \
    defined(__aarch64__) && defined(__clang__) && defined(BENDER_NANBOX_64) && \
    !defined(BENDER_NO_COMPUTED_GOTOS) && !defined(BENDER_NO_INTERPRETER_INTERRUPT) && \
    !defined(BENDER_NO_EV) && !defined(BENDER_GC_PRESSURE_ORACLE) && \
    !defined(BENDER_DEBUG) && !defined(BENDER_NATIVE_V2_TEST) && \
    !defined(BENDER_CALLPROF) && !defined(BENDER_OPCODE_HISTOGRAM) && \
    !defined(__FAST_MATH__)
#define BENDER_NATIVE_FIB_FRAME_SUPPORTED 1
BenderNativeStep bender_native_fib_frame_execute(BenderFiber *, BenderFuncDef *, uint32_t **);
#endif

/* A hidden data symbol instead of a public registration API. Unsupported
 * runtimes define a zero descriptor so a flagged image can refuse loudly. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
extern const BenderNativeCode bender_native_fib_frame_code;

#endif
