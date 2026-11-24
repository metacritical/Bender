/* AI-authored source-shape fixture. Direct test only; not a VM executor.
 * Preconditions: slots[0] is the only tracing reference to an array, slots[1]
 * is nil, both are in a live frame, and no asynchronous GC/callback may occur.
 * The caller must establish these; this function does not establish them.
 */
#include <bender.h>
#ifndef BENDER_NANBOX_64
#error This frozen shape requires the 64-bit NaN-box representation
#endif

/* No functions, allocation, polls or callbacks occur in this C interval.
 * Volatile slot accesses enforce the source-slot clear before publication.
 * This does not by itself prove exclusive roots or machine-code properties. */
void stage0_pointer_publication(volatile Bender *slots) {
    Bender input = slots[0];
    Bender rawbits = input;
    rawbits.u64 &= BENDER_NANBOX_PAYLOADBITS;
    rawbits.u64 <<= BENDER_NANBOX_64_POINTER_SHIFT;
    BenderArray *resident = (BenderArray *) rawbits.pointer;
    Bender nil;
    nil.u64 = bender_nanbox_tag(BENDER_NIL) | 1;
    slots[0] = nil;
    Bender published;
    published.pointer = resident;
    published.u64 >>= BENDER_NANBOX_64_POINTER_SHIFT;
    published.u64 |= bender_nanbox_tag(BENDER_ARRAY);
    slots[1] = published;
}
