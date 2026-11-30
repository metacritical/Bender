/* AI-authored B1 refusal and field-isolation fixture. */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include "gc_nursery_ticket.h"
int main(void) {
    BenderNurseryTicket t = {7, 7, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    size_t counts[BN_TICKET_CHECKS] = {0};
    assert(bn_ticket_check(&t, counts) == BN_TICKET_MARK_COMPLETE);
    for (int i = 0; i < BN_TICKET_CHECKS; i++) {
        BenderNurseryTicket n = t;
        switch (i) {
            case BN_TICKET_SERIAL: n.expected_collection++; break;
            case BN_TICKET_KIND: n.global_major = 0; break;
            case BN_TICKET_FULL: n.full = 0; break;
            case BN_TICKET_DRAINS: n.drains = 0; break;
            case BN_TICKET_DISPATCH: n.dispatch = 0; break;
            case BN_TICKET_ORACLE: n.oracle = 0; break;
            case BN_TICKET_STORAGE: n.storage = 0; break;
            case BN_TICKET_XFB: n.xfb = 0; break;
            case BN_TICKET_WEAK: n.weak_safe = 0; break;
            case BN_TICKET_GENERATION: n.page_generation = 0; break;
            case BN_TICKET_REGISTRY: n.registry = 0; break;
            case BN_TICKET_SUMMARY: n.summary = 0; break;
            case BN_TICKET_B3B: n.b3b_complete = 0; break;
        }
        assert(bn_ticket_check(&n, counts) == BN_TICKET_REFUSED);
        assert(counts[i] == 1);
    }
    t.page_generation = 0; t.registry = 0;
    assert(bn_ticket_check(&t, NULL) == BN_TICKET_REFUSED);
    return 0;
}
