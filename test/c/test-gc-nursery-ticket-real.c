/* AI-authored B1 collection seam fixture. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"
int main(void) {
    assert(!bender_init());
    bender_gcroot(bender_wrap_array(bender_array(0)));
    bender_collect();
    BenderNurseryDecision *d = &bender_vm.nursery_decision;
    assert(d->result == BN_TICKET_REFUSED);
    assert(d->ticket.global_major);
    assert(!d->ticket.page_generation && !d->ticket.registry);
#if BENDER_NURSERY_COUNT
    assert(!bender_vm.nursery_record);
    assert(d->ticket.oracle == (getenv("BENDER_NURSERY_COUNT") && !strcmp(getenv("BENDER_NURSERY_COUNT"), "1") && bender_gc_scoped_mode() != BENDER_GC_SCOPED_NARROW));
#else
    assert(!d->ticket.oracle);
#endif
    bender_collect_minor();
    assert(!d->ticket.global_major && d->result == BN_TICKET_REFUSED);
    BenderNurseryTicket saved = d->ticket;
    uint64_t generation = d->vm_generation;
    d->ticket.available = 1;
    bender_vm.gc_active++;
    bender_collect();
    bender_vm.gc_active--;
    assert(d->invalidated && !d->ticket.available);
    d->invalidated = 0; d->ticket.available = 1; bender_vm.gc_active++;
    bender_collect_fiber_minor(NULL);
    assert(d->invalidated && !d->ticket.available);
    d->invalidated = 0; d->ticket.available = 1;
    bender_collect_process(NULL);
    bender_vm.gc_active--;
    assert(d->invalidated && !d->ticket.available);
    bender_deinit();
    assert(!d->vm_generation && !d->ticket.available);
    assert(!bender_init());
    assert(d->vm_generation && d->vm_generation != generation);
    saved.available = 1; d->ticket.available = 1;
    assert(bn_ticket_consume(&saved, d, saved.collection) == BN_TICKET_REFUSED);
    assert(d->refused[BN_TICKET_VM]);
    bender_deinit();
    return 0;
}
