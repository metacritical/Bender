/* AI-authored unsafe developer-only investigation configuration, not a
 * qualified or fail-closed runtime mode. The native kill switch controls only
 * generated native code; macro-on VM division still uses the helper. */
#ifndef BENDER_NATIVE_DIVIDE_H
#define BENDER_NATIVE_DIVIDE_H
#include <bender.h>
#if BENDER_NATIVE_DIVIDE_AVAILABLE
#define vm_divide() do { \
    Bender op1 = stack[B], op2 = stack[C]; \
    if (BENDER_LIKELY(bender_checktype(op1, BENDER_NUMBER) && bender_checktype(op2, BENDER_NUMBER))) { \
        double x1 = bender_unwrap_number(op1), x2 = bender_unwrap_number(op2); \
        stack[A] = bender_numeric_divide_shared(x1, x2); vm_pcnext(); \
    } else { \
        vm_commit(); Bender a = bender_binop_call("/", "r/", op1, op2); \
        stack = fiber->data + fiber->frame; stack[A] = a; vm_checkgc_pcnext(); \
    } \
} while (0)
#define vm_divide_immediate() do { \
    Bender op1 = stack[B]; \
    if (BENDER_UNLIKELY(!bender_checktype(op1, BENDER_NUMBER))) { \
        vm_commit(); Bender argv_[2] = {op1, bender_wrap_number(CS)}; \
        Bender a = bender_mcall("/", 2, argv_); stack = fiber->data + fiber->frame; \
        stack[A] = a; vm_checkgc_pcnext(); \
    } else { \
        double x1 = bender_unwrap_number(op1); \
        stack[A] = bender_numeric_divide_shared(x1, (double)CS); vm_pcnext(); \
    } \
} while (0)
#else
#define vm_divide() vm_binop(/)
#define vm_divide_immediate() vm_binop_immediate(/)
#endif
#endif
