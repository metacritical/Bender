/* AI-authored: leaf core C functions for native executors.
 *
 * A Tier-B executor normally leaves every call of a C function to the VM:
 * it exits at the CALL PC, the interpreter performs the call, and the next
 * native entry revalidates the executor. For a short loop body that calls
 * string/format or scan-number each iteration, that round trip costs more
 * than the call itself (the print_to_file and parse_integers rows ran
 * slower natively than interpreted).
 *
 * A *leaf* C function is one that, whenever it returns normally, has run no
 * Bender code, switched no fiber, collected no garbage (allocation never
 * collects; only the VM's maybe_collect does) and changed no bytecode,
 * definition or binding. After such a call nothing an executor proved at
 * entry can have changed, so it may continue at the next PC. The executor
 * performs the call exactly like JOP_CALL's C-function branch: the same poll,
 * the same stack-overflow check (by leaving to the VM), the caller PC
 * committed, a C frame pushed with bender_fiber_cframe, the call, the frame
 * popped, the result stored, and JOP_CALL's GC check (when a collection is
 * due it collects and leaves to the VM at the next PC, as the FFI alias path
 * does). A panic inside the call therefore unwinds from exactly the frames
 * and PC the VM would have, with the same message.
 *
 * Identity is by function pointer, never by name or binding: a rebound
 * `string/format` is a different value and takes the VM path. The list is
 * deliberately short; every entry was read for callbacks:
 *
 *   string/format, buffer/format  only when every conversion in the format
 *                                 is plain C (no %v %V %p %m %n %q %j ...,
 *                                 which describe or pretty-print values)
 *   scan-number                   bytes parsing
 *   math/rng-uniform, math/rng-int  the core RNG abstract
 *   ffi/write                    only explicit float32 or uint16 writes
 */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "native_leaf_call.h"
#endif
#include <stddef.h>

extern Bender cfun_string_format(int32_t, Bender *);
extern Bender cfun_string_slice(int32_t, Bender *);
extern Bender cfun_buffer_format(int32_t, Bender *);
extern Bender cfun_buffer_u8(int32_t, Bender *);
extern Bender bender_core_scannumber(int32_t, Bender *);
extern Bender cfun_rng_uniform(int32_t, Bender *);
extern Bender cfun_rng_int(int32_t, Bender *);
#ifdef BENDER_FFI
extern Bender cfun_ffi_buffer_write(int32_t, Bender *);
#endif

/* Characters scanformat may consume between '%' and the conversion. Skipping
 * a superset is safe: when scanformat stops earlier, the conversion it sees
 * is one of these characters and the formatter panics (same frames). */
static int leaf_format_skip(uint8_t c) {
    return c == '-' || c == '+' || c == ' ' || c == '#' || c == '.' ||
           (c >= '0' && c <= '9');
}

static int leaf_format_conversion(uint8_t c) {
    switch (c) {
        case 'c': case 'd': case 'i': case 'D': case 'I': case 'u':
        case 'x': case 'X': case 'o':
        case 'a': case 'A': case 'e': case 'E': case 'f': case 'F':
        case 'g': case 'G': case 's': case 't': case '%':
            return 1;
        default:
            return 0;
    }
}

int bender_native_leaf_format_ok(const uint8_t *fmt, int32_t len) {
    int32_t i = 0;
    while (i < len) {
        if (fmt[i++] != '%') continue;
        if (i < len && fmt[i] == '%') { i++; continue; }
        while (i < len && leaf_format_skip(fmt[i])) i++;
        /* A format ending in '%' panics ("invalid conversion"): leaf. */
        if (i >= len) return 1;
        if (!leaf_format_conversion(fmt[i])) return 0;
        i++;
    }
    return 1;
}

static int leaf_format_arg_ok(int32_t argc, const Bender *argv, int32_t n) {
    if (argc <= n || !bender_checktype(argv[n], BENDER_STRING)) return 0;
    const uint8_t *s = bender_unwrap_string(argv[n]);
    return bender_native_leaf_format_ok(s, bender_string_length(s));
}

BENDER_API BenderCFunction bender_native_leaf_cfun(Bender callee, int32_t argc,
        const Bender *argv) {
    /* The forced-deoptimization differential routes every call to the VM. */
    if (bender_native_force_deopt) return NULL;
    if (!bender_checktype(callee, BENDER_CFUNCTION)) return NULL;
    BenderCFunction cf = bender_unwrap_cfunction(callee);
    if (cf == cfun_string_format)
        return leaf_format_arg_ok(argc, argv, 0) ? cf : NULL;
    if (cf == cfun_buffer_format)
        return leaf_format_arg_ok(argc, argv, 1) ? cf : NULL;
    /* Abstract byte views can call user code. Never probe them before the
     * call poll, or assume the caller's entry proofs survive the callback. */
    if (cf == cfun_string_slice) {
        if (argc < 1 || argc > 3) return NULL;
        switch (bender_type(argv[0])) {
            case BENDER_STRING:
            case BENDER_SYMBOL:
            case BENDER_KEYWORD:
            case BENDER_BUFFER:
                return cf;
            default:
                return NULL;
        }
    }
    if (cf == bender_core_scannumber || cf == cfun_rng_uniform || cf == cfun_rng_int ||
            cf == cfun_buffer_u8)
        return cf;
#ifdef BENDER_FFI
    /* Reuse ffi/write itself. Its scalar conversions have no callbacks;
     * the C frame preserves sandbox and error behavior. Other FFI types
     * (including recursively described aggregates) stay with the VM. */
    if (cf == cfun_ffi_buffer_write && argc == 4 &&
            (bender_keyeq(argv[0], "float") || bender_keyeq(argv[0], "uint16")))
        return cf;
#endif
    return NULL;
}

/* AI-authored: fast validation for non-throwing string/slice calls so valid
 * tight-loop slicing avoids pushing a C frame / setjmp per slice while invalid
 * arguments or out-of-range indices still raise via cfun_string_slice. */
static inline int leaf_string_slice_fast(int32_t argc, const Bender *argv,
                                         const uint8_t **out_bytes,
                                         int32_t *out_len) {
    const uint8_t *bytes = NULL;
    int32_t len = 0;
    int32_t start = 0;
    int32_t end;
    if (argc < 1 || argc > 3) return 0;
    if (!bender_bytes_view(argv[0], &bytes, &len)) return 0;
    if (argc >= 2 && !bender_checktype(argv[1], BENDER_NIL)) {
        if (!bender_checkint(argv[1])) return 0;
        start = bender_unwrap_integer(argv[1]);
        if (start < 0) start = (start + 1) + len;
        if (start < 0 || start > len) return 0;
    }
    if (argc == 3 && !bender_checktype(argv[2], BENDER_NIL)) {
        if (!bender_checkint(argv[2])) return 0;
        end = bender_unwrap_integer(argv[2]);
        if (end < 0) end = (end + 1) + len;
        if (end < 0 || end > len) return 0;
    } else {
        end = len;
    }
    if (end < start) end = start;
    *out_bytes = start ? bytes + start : bytes;
    *out_len = end - start;
    return 1;
}

/* One leaf call at a native CALL PC, JOP_CALL's C-function branch step for
 * step. `fused_arg` is NULL for `call` (arguments on the fiber stack) or the
 * one argument of a call superinstruction (callk / calli / call1), which the
 * VM pushes after its poll. Returns
 *   0  not a leaf call here, or the VM must raise or grow: nothing touched;
 *   2  the call's poll tripped: nothing touched, the VM re-executes the PC;
 *   1  called once, result in *out;
 *   3  as 1, and JOP_CALL's GC check would collect now: the executor stores
 *      the result in its slot, then collects and leaves at the next PC. */
BENDER_API int bender_native_leaf_call(BenderFiber *f, Bender callee, int32_t argc,
                                       const Bender *fused_arg, uint32_t *pc,
                                       Bender *out) {
    const Bender *argv = fused_arg ? fused_arg : f->data + f->stackstart;
    BenderCFunction cf = bender_native_leaf_cfun(callee, argc, argv);
    if (NULL == cf) return 0;
    if (fused_arg) {
        /* The VM's superinstruction pushes its argument (growing the stack
         * if needed) before JOP_CALL's overflow check: the VM's cases. */
        if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack ||
                f->stacktop + 1 > f->capacity) return 0;
    } else if (f->stacktop > f->maxstack) {
        return 0; /* JOP_CALL raises "stack overflow" after its poll. */
    }
    if (cf == cfun_string_slice) {
        const uint8_t *sl_bytes = NULL;
        int32_t sl_len = 0;
        if (leaf_string_slice_fast(argc, argv, &sl_bytes, &sl_len)) {
            if (bender_native_poll(1)) return 2;
            *out = bender_stringv(sl_bytes, sl_len);
            if (!fused_arg) f->stacktop = f->stackstart;
            return bender_native_gc_due() ? 3 : 1;
        }
    } else if (cf == cfun_buffer_u8 && argc == 2 &&
               bender_checktype(argv[0], BENDER_BUFFER) &&
               bender_checkint(argv[1])) {
        BenderBuffer *buf = bender_unwrap_buffer(argv[0]);
        if (buf->count < buf->capacity) {
            if (bender_native_poll(1)) return 2;
            buf->data[buf->count++] = (uint8_t)(bender_unwrap_integer(argv[1]) & 0xFF);
            *out = argv[0];
            if (!fused_arg) f->stacktop = f->stackstart;
            return bender_native_gc_due() ? 3 : 1;
        }
    }
    if (bender_native_poll(1)) return 2;
    if (fused_arg) f->data[f->stacktop++] = fused_arg[0];
    *out = bender_native_alias_call(f, cf, argc, pc);
    return bender_native_gc_due() ? 3 : 1;
}
