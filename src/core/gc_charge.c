/* AI-authored: collection-trigger accounting for an elided birth.
 *
 * The native string/format + buffer/push-string fusion formats straight
 * into the destination buffer and never allocates the intermediate string
 * the VM would allocate (and drop). Without a charge, collections would
 * trigger later natively than in the VM, so weak references and finalizers
 * would observe collections at different points. bender_gc_charge_birth
 * adds to the counters maybe_collect reads exactly what a slab or large
 * birth of `size` bytes by the requesting fiber adds in bender_gcalloc and
 * bender_slab_alloc: the major pressure (next_collection) and the fiber's
 * nursery and lifetime bytes. The block count is not charged: there is no
 * block for a sweep to retire. Collection timing is outside the native
 * contract; this keeps the collection counts in line with the VM's. The trigger counters charged here are
 * reset by the collections they trigger; gc_total_bytes is monotonic in the
 * VM too (it only decides when a fiber has earned its own pages). */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_charge.h"
#endif

void bender_gc_charge_birth(size_t size) {
    bender_vm.next_collection += size;
    BENDER_PRESSURE_CHARGE(size);
    size_t slot = 0;
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
        if (size <= bender_slab_classes[i]) { slot = bender_slab_classes[i]; break; }
    }
    if (0 == slot) return; /* large path: malloc, no nursery accounting */
    BenderFiber *req = (NULL != bender_vm.gc_alloc_ctx)
        ? bender_vm.gc_alloc_ctx : bender_vm.fiber;
    if (NULL != req) {
        req->gc_nursery_bytes += slot;
        req->gc_total_bytes += slot;
    }
    /* The global young bytes are deliberately not charged. In the VM the
     * dead result strings of a steady loop come back off the young free
     * list, whose pop path charges no young bytes, and each one is a block
     * that raises the global-minor threshold (block_count * 256); charging
     * young bytes without the block fired about ten times the VM's global
     * minors on a format/push churn probe. */
}
