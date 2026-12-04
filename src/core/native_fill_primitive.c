/* AI-authored linked fast paths for two core primitives. No generic C call,
 * C frame, callback, retained pointer or unchecked buffer write. */
#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "native_fib_frame.h"
#include "native_fill_primitive.h"
#endif
#include <string.h>

#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && !defined(BENDER_TTFX_SITE_PROFILE)
/* Compare the executable's actual core function addresses. An opaque AOT
 * constant or the preceding load instruction alone proves no identity. */
extern Bender cfun_rng_uniform(int32_t, Bender *);
extern Bender cfun_buffer_push_float64(int32_t, Bender *);

static int native_fill_call_ready(BenderFiber *fiber, int32_t argc) {
    int64_t top = (int64_t)fiber->stackstart + argc;
    /* The VM would materialize all arguments and the C frame. If that could
     * grow the stack, alter pressure, or overflow, the VM performs the call.
     * Check the VM's collection gate before the poll. Neither successful
     * primitive allocates or changes pressure between here and CALL's gate. */
    /* AI-authored: a hard no-JIT image sets BENDER_SANDBOX_FFI_JIT at
     * startup, which forbids *generating* machine code. Neither primitive
     * generates code, calls FFI, or touches the file system or network, so
     * that bit alone must not refuse them; otherwise every --no-jit image
     * (and every no-JIT control measurement) ran with these paths dead.
     * Any other sandbox restriction still sends the call to the VM. */
    return bender_vm.fiber == fiber && !bender_vm.profile_table &&
           !(bender_vm.sandbox_flags & ~(uint32_t)BENDER_SANDBOX_FFI_JIT) &&
           !bender_native_force_deopt &&
           !fiber->stack_overflowed && !(fiber->flags & BENDER_FIBER_BREAKPOINT) &&
           !(bender_fiber_frame(fiber)->func->gc.flags & BENDER_FUNCFLAG_TRACE) &&
           top <= fiber->maxstack && top + BENDER_FRAME_SIZE <= fiber->capacity &&
           !bender_native_gc_due();
}
#endif

int bender_native_rng_draw(BenderFiber *fiber, Bender callee, int32_t argc,
                           const Bender *argv, Bender *out) {
#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && !defined(BENDER_TTFX_SITE_PROFILE)
    if (argc != 1 || !bender_checktype(callee, BENDER_CFUNCTION) ||
            bender_unwrap_cfunction(callee) != cfun_rng_uniform) return 0;
    BenderRNG *rng = bender_checkabstract(argv[0], &bender_rng_type);
    if (!rng || !native_fill_call_ready(fiber, argc)) return 0;
    if (bender_native_poll(1)) return -1;
    *out = bender_wrap_number(bender_rng_double(rng));
    return 1;
#else
    (void)fiber; (void)callee; (void)argc; (void)argv; (void)out;
    return 0;
#endif
}

int bender_native_f64_append(BenderFiber *fiber, Bender callee, int32_t argc,
                             const Bender *argv, Bender *out) {
#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED) && !defined(BENDER_TTFX_SITE_PROFILE)
    if (argc != 3 || !bender_checktype(callee, BENDER_CFUNCTION) ||
            bender_unwrap_cfunction(callee) != cfun_buffer_push_float64 ||
            !bender_checktype(argv[0], BENDER_BUFFER) || !bender_checktype(argv[1], BENDER_KEYWORD) ||
            !bender_checktype(argv[2], BENDER_NUMBER)) return 0;
    BenderBuffer *buffer = bender_unwrap_buffer(argv[0]);
    BenderKeyword order = bender_unwrap_keyword(argv[1]);
    if (bender_string_length(order) != 6 || memcmp(order, "native", 6) ||
            (buffer->gc.flags & BENDER_BUFFER_FLAG_NO_REALLOC) ||
            buffer->count < 0 || (int64_t)buffer->count + (int64_t)sizeof(double) > buffer->capacity ||
            !native_fill_call_ready(fiber, argc)) return 0;
    if (bender_native_poll(1)) return -1;
    double number = bender_unwrap_number(argv[2]);
    memcpy(buffer->data + buffer->count, &number, sizeof(number));
    buffer->count += sizeof(number);
    *out = argv[0];
    return 1;
#else
    (void)fiber; (void)callee; (void)argc; (void)argv; (void)out;
    return 0;
#endif
}
