/* AI-authored collection evidence and single-use capability. No resets. */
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
    BN_TICKET_GENERATION, BN_TICKET_REGISTRY, BN_TICKET_SUMMARY, BN_TICKET_B6, BN_TICKET_VM, BN_TICKET_USE, BN_TICKET_EXTENT, BN_TICKET_CHECKS
} BenderNurseryTicketCheck;
typedef struct {
    uint64_t collection, expected_collection, page_generation;
    int global_major, full, drains, dispatch, oracle, storage, xfb, weak_safe;
    int registry, summary, b6_complete; /* B6 pending: physical registry binding. */
    uint64_t vm_generation, expected_vm_generation;
    int available;
    int root_drain, env_drain; int extent;
} BenderNurseryTicket;
typedef struct {
    BenderNurseryTicket ticket;
    uint64_t vm_generation;
    int root_drain, env_drain, invalidated;
    BenderNurseryTicketResult result;
    size_t refused[BN_TICKET_CHECKS];
} BenderNurseryDecision;
/* Evaluate every predicate so refusal counters remain useful while the
 * representation fields deliberately remain invalid. No pointer escapes. */
static BenderNurseryTicketResult bn_ticket_check(BenderNurseryTicket *t,
                                                size_t *refused) {
    int good[BN_TICKET_CHECKS] = {
        t->collection && t->collection == t->expected_collection,
        t->global_major, t->full, t->drains && t->root_drain && t->env_drain, t->dispatch, t->oracle,
        t->storage, t->xfb, t->weak_safe, t->page_generation != 0, t->registry, t->summary, t->b6_complete,
        t->vm_generation && t->vm_generation == t->expected_vm_generation, t->available, t->extent
    };
#ifndef BENDER_NURSERY_TEST_SKIP_CONSUME
    t->available = 0; /* Consume on first attempt, including refusal. */
#endif
#ifdef BENDER_NURSERY_TEST_IGNORE_DRAIN
    good[BN_TICKET_DRAINS] = t->drains;
#endif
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
/* The decision owns the capability: copies cannot replenish it. Production
 * must enter here, not the predicate-only synthetic test seam above. */
static BenderNurseryTicketResult bn_ticket_consume(BenderNurseryTicket *t,
                                                  BenderNurseryDecision *d,
                                                  uint64_t collection) {
    t->expected_collection = collection;
#ifndef BENDER_NURSERY_TEST_SKIP_VM
    t->expected_vm_generation = d->vm_generation;
#endif
    t->available = t->available && d->ticket.available && !d->invalidated;
#ifndef BENDER_NURSERY_TEST_SKIP_CONSUME
    d->ticket.available = 0;
#endif
    return bn_ticket_check(t, d->refused);
}
#endif
#endif
