/* AI-authored fusion of the original bytecode shape
 *
 *   (call R string/format)
 *   (push2 B R)
 *   (ldc C buffer/push-string)
 *   (call W C)
 *
 * emitted by tools/native-format-fusion.ben. It recognizes no function name,
 * benchmark or profile: the emitter proves the shape from the original words
 * and this helper rechecks the live callees, operands and VM state at the
 * original CALL PC. The formatted bytes come from the very same
 * bender_buffer_format used by string/format, so result bits, format errors
 * and FP behavior are the interpreter's, not a second formatter.
 *
 * Bytes are formatted into the destination's *spare* capacity through a
 * non-reallocating view. The destination count is committed only after the
 * formatter returned, so a panic mid-format leaves every observable byte and
 * the count exactly as the two-call VM path would (the partially written
 * spare bytes are beyond count). A conservative output bound makes growth
 * impossible; anything outside that bound declines to the VM. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "fiber.h"
#include "gc.h"
#include "util.h"
#include "native_fill_primitive.h"
#include "gc_charge.h"
#include "native_format_fusion.h"
#endif
#include <string.h>

#if defined(BENDER_NATIVE_LINKED_PRIMS)

/* Addresses of the actual core functions. An ldc constant or a matching
 * instruction word alone is not proof of callee identity. */
extern Bender cfun_string_format(int32_t, Bender *);
extern Bender cfun_buffer_chars(int32_t, Bender *);

/* Accept only bare conversions, which cannot call a user tostring /
 * pretty / JDN callback, yield the fiber, or produce an unbounded item.
 * Returns an upper bound on the bytes the conversions write, or -1 to
 * decline. A bare integer conversion (pp_integer.h) writes at most 23
 * bytes, %c one byte, and every other accepted conversion at most MAX_ITEM
 * (256) bytes before the formatter itself panics. */
static int64_t native_bare_format(const uint8_t *s, int32_t len) {
    int32_t i = 0;
    int64_t bound = 0;
    while (i < len) {
        if (s[i] != '%') { ++i; continue; }
        if (++i >= len) return -1;
        if (s[i] == '%') { ++i; continue; }
        switch (s[i]) {
            case 'd': case 'i': case 'u': case 'x': case 'X': case 'o':
                bound += 24; ++i;
                break;
            case 'c':
                bound += 8; ++i;
                break;
            case 'a': case 'A': case 'e': case 'E': case 'f': case 'F':
            case 'g': case 'G':
                bound += 256; ++i;
                break;
            default:
                return -1;
        }
    }
    return bound;
}

static int native_format_ready(BenderFiber *fiber, int32_t argc) {
    int64_t top = (int64_t)fiber->stackstart + argc;
    /* Both original CALLs poll and run the VM's collection check; both
     * argument pushes check collection. Require exactly the same unobserved
     * state before doing any of their work. */
    /* P10 Phase C: cfunction replacements need no profile recording. */
    return bender_vm.fiber == fiber &&
           !(bender_vm.sandbox_flags & ~(uint32_t)BENDER_SANDBOX_FFI_JIT) &&
           !bender_native_force_deopt && !fiber->stack_overflowed &&
           !(fiber->flags & BENDER_FIBER_BREAKPOINT) &&
           !(bender_fiber_frame(fiber)->func->gc.flags & BENDER_FUNCFLAG_TRACE) &&
           top <= fiber->maxstack && top + BENDER_FRAME_SIZE <= fiber->capacity &&
           !bender_native_gc_due();
}

#endif

int bender_native_format_push(BenderFiber *fiber, Bender format_callee,
                              Bender push_callee, int32_t argc,
                              const Bender *argv, Bender dest, Bender *out) {
#if defined(BENDER_NATIVE_LINKED_PRIMS)
    if (argc < 1) return 0;
    if (!bender_checktype(format_callee, BENDER_CFUNCTION) ||
            bender_unwrap_cfunction(format_callee) != cfun_string_format) return 0;
    if (!bender_checktype(push_callee, BENDER_CFUNCTION) ||
            bender_unwrap_cfunction(push_callee) != cfun_buffer_chars) return 0;
    if (!bender_checktype(dest, BENDER_BUFFER)) return 0;
    BenderBuffer *buffer = bender_unwrap_buffer(dest);
    if ((buffer->gc.flags & BENDER_BUFFER_FLAG_NO_REALLOC) ||
            buffer->count < 0 || buffer->count > buffer->capacity) return 0;
    const uint8_t *fmt = NULL;
    int32_t fmtlen = 0;
    if (!bender_bytes_view(argv[0], &fmt, &fmtlen) || !fmt || fmtlen < 0) return 0;
    int64_t items = native_bare_format(fmt, fmtlen);
    if (items < 0) return 0;
    int64_t spare = (int64_t)buffer->capacity - buffer->count;
    /* Literals are copied verbatim; `items` bounds the conversions. Refuse
     * growth so the VM keeps reallocation, GC pressure and the buffer
     * size-limit error exactly. */
    if ((int64_t)fmtlen + items > spare) return 0;
    if (!native_format_ready(fiber, argc)) return 0;
    /* The two original CALL polls are charged together. If they would
     * park, the VM re-executes the unmodified first CALL PC. */
    /* With fewer than two polls left the VM would run string/format and
     * park at buffer/push-string's poll; decline so the ordinary per-CALL
     * code below (leaf call, then the VM) parks exactly there. */
    if (!bender_native_poll_room(2)) return 0;

    BenderBuffer view;
    memset(&view, 0, sizeof(view));
    view.data = buffer->data + buffer->count;
    view.capacity = (int32_t)spare;
    view.gc.flags = BENDER_MEM_DISABLED | BENDER_BUFFER_FLAG_NO_REALLOC;
    /* string/format's own C frame, exactly as JOP_CALL pushes it, so a
     * format error unwinds through the same frames with the same message.
     * native_format_ready proved the frame fits: no reallocation, and the
     * arguments stay where argv points. */
    bender_native_poll_consume(1); /* string/format's CALL */
    bender_fiber_cframe(fiber, cfun_string_format);
    bender_buffer_format(&view, (const char *)fmt, 0, argc,
                         fiber->data + fiber->frame);
    bender_fiber_popframe(fiber);
    /* The VM would have allocated string/format's result string here and
     * dropped it at once: charge that birth to the collection triggers so
     * collections land where they would in the VM. */
    bender_gc_charge_birth(sizeof(BenderStringHead) + (size_t) view.count + 1);
    bender_native_poll_consume(1); /* buffer/push-string's CALL */
    buffer->count += view.count;
    *out = dest;
    /* JOP_CALL's GC check after buffer/push-string: the executor collects
     * and leaves at the next PC (3), as the leaf-call path does. */
    return bender_native_gc_due() ? 3 : 1;
#else
    (void)fiber; (void)format_callee; (void)push_callee; (void)argc;
    (void)argv; (void)dest; (void)out;
    return 0;
#endif
}
