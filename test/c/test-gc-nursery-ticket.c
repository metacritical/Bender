/* AI-authored capability and predicate isolation fixture. */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include "gc_nursery_ticket.h"
static BenderNurseryTicket clean(void) {
    BenderNurseryTicket t = {0};
    t.collection = t.expected_collection = 7;
    t.page_generation = t.global_major = t.full = t.drains = t.dispatch = 1;
    t.oracle = t.storage = t.xfb = t.weak_safe = t.registry = t.summary = 1;
    t.extent = t.b6_complete = t.available = t.root_drain = t.env_drain = 1;
    t.vm_generation = t.expected_vm_generation = 9;
    return t;
}
int main(void) {
    size_t counts[BN_TICKET_CHECKS] = {0};
    for (int i = 0; i < BN_TICKET_CHECKS; i++) {
        BenderNurseryTicket n = clean();
        switch (i) {
            case BN_TICKET_SERIAL: n.expected_collection++; break;
            case BN_TICKET_KIND: n.global_major = 0; break;
            case BN_TICKET_FULL: n.full = 0; break;
            case BN_TICKET_DRAINS: n.env_drain = 0; break;
            case BN_TICKET_DISPATCH: n.dispatch = 0; break;
            case BN_TICKET_ORACLE: n.oracle = 0; break;
            case BN_TICKET_STORAGE: n.storage = 0; break;
            case BN_TICKET_XFB: n.xfb = 0; break;
            case BN_TICKET_WEAK: n.weak_safe = 0; break;
            case BN_TICKET_GENERATION: n.page_generation = 0; break;
            case BN_TICKET_REGISTRY: n.registry = 0; break;
            case BN_TICKET_SUMMARY: n.summary = 0; break;
            case BN_TICKET_B6: n.b6_complete = 0; break;
            case BN_TICKET_VM: n.expected_vm_generation++; break;
            case BN_TICKET_USE: n.available = 0; break; case BN_TICKET_EXTENT: n.extent = 0; break;
        }
        assert(bn_ticket_check(&n, counts) == BN_TICKET_REFUSED);
        assert(counts[i] == 1);
    }
    BenderNurseryTicket incomplete = clean();
    incomplete.root_drain = 0;
    assert(bn_ticket_check(&incomplete, NULL) == BN_TICKET_REFUSED);
    BenderNurseryTicket pending = clean();
    pending.b6_complete = 0;
    size_t only[BN_TICKET_CHECKS] = {0};
    assert(bn_ticket_check(&pending, only) == BN_TICKET_REFUSED);
    for (int i = 0; i < BN_TICKET_CHECKS; i++) assert(only[i] == (i == BN_TICKET_B6));
    BenderNurseryTicket t = clean();
    assert(bn_ticket_check(&t, NULL) == BN_TICKET_MARK_COMPLETE);
    assert(bn_ticket_check(&t, NULL) == BN_TICKET_REFUSED);
    BenderNurseryDecision d = {0};
    d.vm_generation = 9;
    d.ticket = clean();
    t = d.ticket;
    assert(bn_ticket_consume(&t, &d, 8) == BN_TICKET_REFUSED);
    d.ticket = clean(); t = d.ticket; d.vm_generation++;
    assert(bn_ticket_consume(&t, &d, 7) == BN_TICKET_REFUSED);
    d.vm_generation = 9; d.ticket = clean(); t = d.ticket;
    assert(bn_ticket_consume(&t, &d, 7) == BN_TICKET_MARK_COMPLETE);
    t = clean();
    assert(bn_ticket_consume(&t, &d, 7) == BN_TICKET_REFUSED);
    return 0;
}
