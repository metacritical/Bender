/* AI-authored B1 collection seam fixture. */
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
    bender_deinit();
    return 0;
}
