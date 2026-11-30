/* AI-authored B1 collection evidence. No reset authorization in B1. */
#ifndef BENDER_GC_NURSERY_TICKET_H
#define BENDER_GC_NURSERY_TICKET_H
#if BENDER_NURSERY_PAGES
#include <stdint.h>
#include <stddef.h>
typedef enum {
    BN_TICKET_REFUSED, BN_TICKET_MARK_COMPLETE
} BenderNurseryTicketResult;
typedef enum {
    BN_TICKET_SERIAL, BN_TICKET_KIND, BN_TICKET_FULL,
    BN_TICKET_DRAINS, BN_TICKET_DISPATCH, BN_TICKET_ORACLE,
    BN_TICKET_STORAGE, BN_TICKET_XFB, BN_TICKET_WEAK,
    BN_TICKET_GENERATION, BN_TICKET_REGISTRY, BN_TICKET_SUMMARY, BN_TICKET_B3B, BN_TICKET_CHECKS
} BenderNurseryTicketCheck;
typedef struct {
    uint64_t collection, expected_collection, page_generation;
    int global_major, full, drains, dispatch, oracle, storage, xfb, weak_safe;
    int registry, summary, b3b_complete; /* Production stays zero until B3b. */
} BenderNurseryTicket;
typedef struct {
    BenderNurseryTicket ticket;
    BenderNurseryTicketResult result;
    size_t refused[BN_TICKET_CHECKS];
} BenderNurseryDecision;
/* Evaluate every predicate so refusal counters remain useful while the
 * representation fields deliberately remain invalid. No pointer escapes. */
static BenderNurseryTicketResult bn_ticket_check(const BenderNurseryTicket *t,
                                                size_t *refused) {
    int good[BN_TICKET_CHECKS] = {
        t->collection && t->collection == t->expected_collection,
        t->global_major, t->full, t->drains, t->dispatch, t->oracle,
        t->storage, t->xfb, t->weak_safe, t->page_generation != 0, t->registry, t->summary, t->b3b_complete
    };
    int valid = 1;
    for (int i = 0; i < BN_TICKET_CHECKS; i++) {
#ifdef BENDER_NURSERY_TICKET_TEST_BYPASS
        if (i == BENDER_NURSERY_TICKET_TEST_BYPASS) good[i] = 1;
#endif
        if (!good[i]) {
            valid = 0;
            if (refused && refused[i] != SIZE_MAX) refused[i]++;
        }
    }
    return valid ? BN_TICKET_MARK_COMPLETE : BN_TICKET_REFUSED;
}
#endif
#endif
