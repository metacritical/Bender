/* AI-authored B5b (docs/internals/nursery-c3b-plan.md): fresh unlisted
 * nursery births with a materialization fallback. Built only with
 * BENDER_NURSERY_PAGES=1 and enabled only by BENDER_NURSERY=pages plus
 * BENDER_NURSERY_UNLISTED=1, both read once at VM init. Nothing is reset.
 *
 * Representation. An eligible birth (tuple, struct, non-interned string) on
 * a fresh dedicated page -- its owner's current OPEN page, generation valid,
 * no debt, first slot -- is not prepended to an object list. The page's
 * side-table entry becomes authoritative: lifecycle_unlisted says every object
 * of the extent [extent_start, extent_end) is off the lists, the page joins
 * the table's unlisted list, and the B3c exact count proves the extent has
 * no holes. Later births on that page append to the extent, also unlisted.
 * Births stay counted in block_count and charged to pressure exactly as
 * before.
 *
 * Materialization (B4's bn_life_list) links an unlisted page's objects onto
 * the owner fiber's heap lists, which is exactly where the listed birth
 * would have filed them. It runs before anything reads the object lists:
 * every collection entry (so every mark pre-clear, sweep, verifier, census
 * and oracle inside a collection sees today's listed heap), the scoped
 * no-candidate probe, completion retirement of a fiber's lists, fiber death
 * (with death and pending debt), mixed exits, and teardown. Removing table
 * metadata for an unlisted page aborts, so a missed seam is loud. No birth
 * is unlisted during a collection or teardown. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "fiber.h"
#endif
#if BENDER_NURSERY_PAGES
/* The amalgamation splices this header in place (src/boot/boot.ben). */
#include "gc_nursery_lifecycle.h"

static int np_unlisted_type(const BenderGCObject *mem) {
    int type = mem->flags & BENDER_MEM_TYPEBITS;
    return type == BENDER_MEMORY_TUPLE || type == BENDER_MEMORY_STRUCT ||
        type == BENDER_MEMORY_STRING;
}

/* The birth seam. Returns 1 when the object stays unlisted. Called after
 * bender_slab_alloc_typed bumped and recorded the slot in the extent. */
BENDERGC_PRIVATE int bender_np_unlisted_birth(void *page, BenderGCObject *mem) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == page || NULL == ss || !ss->nursery_unlisted_on) return 0;
    BenderNurseryPages *t = &ss->nursery_pages;
    BenderNurseryPageEntry *e = bender_np_lookup(t, page);
    if (NULL == e) return 0;
    BenderSlabPage *p = page;
    BenderFiber *f = bender_vm.fiber;
    char *slot = (char *) BENDER_SLAB_SLOTS(p);
    if (e->lifecycle_unlisted) {
        /* Every object on an unlisted page must be unlisted: a listed one
         * would be filed twice by materialization. */
        if (NULL == e->record || e->record->fiber != (void *) f ||
                NULL != bender_vm.gc_alloc_ctx || !np_unlisted_type(mem) ||
                !e->extent_exact || !e->extent_slot ||
                e->extent_count != (size_t) p->live ||
                (char *) mem != slot + e->extent_end - e->extent_slot ||
                e->extent_end - e->extent_start != e->extent_count * e->extent_slot) {
            fprintf(stderr, "nursery unlisted: inconsistent birth on page %p\n", page);
            abort();
        }
        t->unlisted_objects++;
        return 1;
    }
    if (NULL == f || NULL != bender_vm.gc_alloc_ctx || bender_vm.gc_active ||
            !np_unlisted_type(mem) || NULL == e->record ||
            e->state != BENDER_NP_OPEN || !e->generation || e->lifecycle_debt ||
            p->mixed || p->isolated || 0 == f->gc_owner ||
            p->owner != f->gc_owner || e->owner != f->gc_owner ||
            p->class_index < 0 || p->class_index >= BENDER_SLAB_NCLASSES ||
            e->record->current[p->class_index] != p ||
            (NULL != e->record->fiber && e->record->fiber != (void *) f) ||
            !e->extent_exact || e->extent_start || e->extent_count != 1 ||
            e->extent_end != e->extent_slot || 1 != p->live || (char *) mem != slot)
        return 0;
    e->record->fiber = f;
    bender_np_unlisted_mark(t, page);
    return 1;
}

/* Materialize one page onto its owner fiber's lists (no-op when listed). */
BENDERGC_PRIVATE void bender_np_list_page(BenderSlabState *ss, void *page) {
    if (NULL == ss) return;
    BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, page);
    if (NULL == e || !e->lifecycle_unlisted) return;
    BenderFiber *f = NULL != e->record ? e->record->fiber : NULL;
    if (NULL == f || f->gc_owner != e->owner) {
        fprintf(stderr, "nursery unlisted: page %p has no owner fiber\n", page);
        abort();
    }
    bn_life_list(ss, page, (BenderGCObject **) &f->heap_lists[0],
                 (BenderGCObject **) &f->heap_lists[1]);
}

/* Collection entry and teardown: list every unlisted page. Under
 * BENDER_HEAP_VERIFY the unlisted and extent verifiers inspect the pages
 * first, while they are still unlisted. */
BENDERGC_PRIVATE void bender_np_list_all(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || NULL == ss->nursery_pages.unlisted_head) return;
    if (bender_heap_verify_on()) {
        bender_np_unlisted_verify(ss, "unlisted-entry");
        BENDER_NP_EXTENT_VERIFY(ss, NULL, "unlisted-entry");
    }
    while (NULL != ss->nursery_pages.unlisted_head)
        bender_np_list_page(ss, ss->nursery_pages.unlisted_head);
}

/* Teardown: list everything, then refuse unlisted births for good. */
BENDERGC_PRIVATE void bender_np_list_teardown(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    bender_np_list_all();
    if (NULL != ss) ss->nursery_unlisted_on = 0;
}

typedef struct {
    BenderSlabState *ss;
    unsigned debt;
} NPListOwner;

static void np_list_owner_page(const BenderNurseryPageEntry *entry, void *ctx) {
    NPListOwner *c = ctx;
    BenderNurseryPageEntry *e = bender_np_lookup(&c->ss->nursery_pages, entry->page);
    if (c->debt) bn_life_page_debt(e, c->debt | (e->lifecycle_unlisted ? BN_LIFE_PENDING : 0));
    bender_np_list_page(c->ss, entry->page);
}

static void np_list_owner(BenderFiber *f, unsigned debt) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || NULL == f || !ss->nursery_unlisted_on) return;
    BenderNurseryOwner *r = bender_np_owner(&ss->nursery_pages, f->gc_owner);
    if (NULL == r) return;
    if (NULL != r->fiber && r->fiber != (void *) f) abort();
    NPListOwner c = {ss, debt};
    bender_np_chain(&ss->nursery_pages, r->head, np_list_owner_page, &c);
}

/* Completion retirement splices a fiber's lists into the globals. */
BENDERGC_PRIVATE void bender_np_list_owner(BenderFiber *f) {
    np_list_owner(f, 0);
}

/* A dying fiber's objects go to its lists, which deinit parks on
 * sweep_pending. Every page of the owner keeps sticky death debt; pages
 * listed here also carry pending debt. The owner record is retired next. */
BENDERGC_PRIVATE void bender_np_fiber_death(BenderFiber *f) {
    np_list_owner(f, BN_LIFE_DEATH);
}

/* Quarantined slots keep a page's occupancy: sticky for this generation. */
BENDERGC_PRIVATE void bender_np_quarantine_debt(BenderGCObject *mem) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL == ss || !ss->nursery_unlisted_on) return;
    BenderSlabPage *p = bender_slab_page_for(mem);
    BenderNurseryPageEntry *e = NULL != p ? bender_np_lookup(&ss->nursery_pages, p) : NULL;
    if (NULL != e) bn_life_page_debt(e, BN_LIFE_QUARANTINE);
}

BENDERGC_PRIVATE size_t bender_np_unlisted_total(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    return NULL != ss ? ss->nursery_pages.unlisted_objects : 0;
}

/* G1b recount: an unlisted page's occupied slots are its extent. */
BENDERGC_PRIVATE void bender_np_unlisted_count_pages(BenderSlabState *ss) {
    for (void *page = ss->nursery_pages.unlisted_head; NULL != page;) {
        BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, page);
        ((BenderSlabPage *) page)->dirty += (int32_t) e->extent_count;
        page = e->unlisted_next;
    }
}

static void np_unlisted_fail(const char *where, const void *page, const char *why) {
    fprintf(stderr, "heap-verify(%s): unlisted nursery page %p: %s\n", where, page, why);
    abort();
}

/* Heap verifier for the unlisted representation, independent of the object
 * lists (the extent verifier separately proves no listed object lies on an
 * unlisted page): list shape and totals, owner identity, exact hole-free
 * extent equal to the page's occupancy, and allowlisted types throughout. */
BENDERGC_PRIVATE void bender_np_unlisted_verify(BenderSlabState *ss, const char *where) {
#ifdef BENDER_NP_TEST_VERIFY_IGNORE_UNLISTED
    (void) ss; (void) where;
    return;
#endif
    BenderNurseryPages *t = &ss->nursery_pages;
    size_t pages = 0, objects = 0, flagged = 0;
    void *prev = NULL;
    for (void *page = t->unlisted_head; NULL != page;) {
        BenderNurseryPageEntry *e = bender_np_lookup(t, page);
        BenderSlabPage *p = page;
        if (NULL == e || !e->lifecycle_unlisted || e->unlisted_prev != prev ||
                ++pages > t->count) np_unlisted_fail(where, page, "list");
        if (NULL == e->record || NULL == e->record->fiber ||
                ((BenderFiber *) e->record->fiber)->gc_owner != e->owner ||
                p->owner != e->owner || p->mixed || p->magic != BENDER_SLAB_MAGIC)
            np_unlisted_fail(where, page, "owner");
        size_t slot = bender_slab_classes[p->class_index];
        if (!e->extent_exact || e->extent_slot != slot || e->extent_start ||
                e->extent_end != (size_t) p->bump || !e->extent_count ||
                e->extent_end - e->extent_start != e->extent_count * slot ||
                e->extent_count != (size_t) p->live)
            np_unlisted_fail(where, page, "extent");
        for (size_t off = e->extent_start; off < e->extent_end; off += slot) {
            BenderGCObject *h = (void *) ((char *) BENDER_SLAB_SLOTS(p) + off);
            if (!np_unlisted_type(h) || (h->flags & BENDER_MEM_DISABLED))
                np_unlisted_fail(where, page, "type");
        }
        objects += e->extent_count;
        prev = page;
        page = e->unlisted_next;
    }
    for (size_t i = 0; i < t->capacity; i++)
        if (t->slots[i].page && t->slots[i].lifecycle_unlisted) flagged++;
    if (pages != t->unlisted_pages || flagged != pages || objects != t->unlisted_objects)
        np_unlisted_fail(where, t->unlisted_head, "totals");
}

#if defined(BENDER_NP_TEST_MARK_SKIP) || defined(BENDER_NP_TEST_SWEEP_LIVE)
BENDERGC_PRIVATE int bender_np_test_fresh(void *head) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderSlabPage *p = NULL != ss ? bender_slab_page_for(head) : NULL;
    BenderNurseryPageEntry *e = NULL != p ? bender_np_lookup(&ss->nursery_pages, p) : NULL;
    return NULL != e && e->lifecycle_fresh;
}
#endif
#endif
