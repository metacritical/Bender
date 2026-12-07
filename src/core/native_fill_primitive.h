/* AI-authored private interface for non-allocating calls in linked executors.
 * 0: original VM call owns all effects; -1: the original call poll parked;
 * 1: the effect happened once and the result is in *out. */
#ifndef BENDER_NATIVE_FILL_PRIMITIVE_H
#define BENDER_NATIVE_FILL_PRIMITIVE_H

/* AI-authored (Phase 3e): the linked call primitives (this file's helpers,
 * native_format_fusion.c) need only the executor tier and the ordinary
 * VM poll / GC-gate API. They used to be tied to the Apple-arm64-clang
 * fib-frame certification (native_fib_frame.h), which made them inert on
 * every other target; nothing in them depends on that platform. Builds with
 * debug, observer or test instrumentation keep the VM path. */
#if defined(BENDER_NATIVE_EXECUTORS) && !defined(BENDER_TTFX_SITE_PROFILE) && \
    !defined(BENDER_GC_PRESSURE_ORACLE) && !defined(BENDER_DEBUG) && \
    !defined(BENDER_NATIVE_V2_TEST) && !defined(BENDER_CALLPROF) && \
    !defined(BENDER_OPCODE_HISTOGRAM)
#define BENDER_NATIVE_LINKED_PRIMS 1
#endif

int bender_native_rng_draw(BenderFiber *, Bender, int32_t, const Bender *, Bender *);
int bender_native_f64_append(BenderFiber *, Bender, int32_t, const Bender *, Bender *);

#endif
