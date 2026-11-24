/* AI-authored internal skeleton: no target or build is certified. */
#ifndef BENDER_NATIVE_STRICT_FP_H
#define BENDER_NATIVE_STRICT_FP_H

/* BASIC is reserved for a future independently certified bounded operation set. */
typedef enum {
    BENDER_NATIVE_STRICT_FP_BASIC = 1u << 0
} BenderNativeStrictFpCaps;

#if defined(__GNUC__) || defined(__clang__)
#define BENDER_STRICT_FP_INTERNAL __attribute__((visibility("hidden")))
#else
#define BENDER_STRICT_FP_INTERNAL
#endif
BENDER_STRICT_FP_INTERNAL unsigned bender_native_strict_fp_caps(void);
#undef BENDER_STRICT_FP_INTERNAL
#endif
