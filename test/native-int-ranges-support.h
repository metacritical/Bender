/* AI-authored: compile-time capability, independent of fixture emission.
 * Keep in sync with guard-condition in tools/native-loop-strip.ben. */
#ifndef BENDER_TEST_INT_RANGES_SUPPORT_H
#define BENDER_TEST_INT_RANGES_SUPPORT_H
#include <bender.h>
#include <float.h>
#if defined(BENDER_NATIVE_EXECUTORS) && !defined(BENDER_NO_NATIVE_EXECUTORS) && \
    defined(__aarch64__) && (defined(__clang__) || defined(__GNUC__)) && \
    !defined(__NVCOMPILER) && !defined(__INTEL_COMPILER) && !defined(__INTEL_LLVM_COMPILER) && \
    defined(BENDER_NANBOX_64) && FLT_EVAL_METHOD == 0 && \
    (!defined(BENDER_NATIVE_LOOP_STRIPS) || BENDER_NATIVE_LOOP_STRIPS)
#define BENDER_TEST_INT_RANGES_SUPPORTED 1
#endif
#endif
