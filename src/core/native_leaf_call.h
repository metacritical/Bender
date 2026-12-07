/* AI-authored private interface: core C functions that a native executor may
 * call in place (JOP_CALL's C-frame discipline, see
 * src/core/native_leaf_call.c) and then keep running natively. */
#ifndef BENDER_NATIVE_LEAF_CALL_H
#define BENDER_NATIVE_LEAF_CALL_H

#include <stdint.h>
#include <bender.h>

/* The C function to call when `callee` is a leaf core C function for this
 * argument list, otherwise NULL (the executor then leaves the call to the
 * VM). Pure test: reads the callee and arguments, changes nothing. */
BENDER_API BenderCFunction bender_native_leaf_cfun(Bender callee, int32_t argc,
        const Bender *argv);

/* Perform one leaf call at a native CALL PC (see native_leaf_call.c):
 * 0 VM, 1 done, 2 poll tripped, 3 done and a collection is due. */
BENDER_API int bender_native_leaf_call(BenderFiber *f, Bender callee, int32_t argc,
                                       const Bender *fused_arg, uint32_t *pc,
                                       Bender *out);

/* 1 when the format bytes contain only conversions whose formatting is
 * plain C (no describe / pretty / JDN / tostring hooks), else 0. */
int bender_native_leaf_format_ok(const uint8_t *fmt, int32_t len);

#endif
