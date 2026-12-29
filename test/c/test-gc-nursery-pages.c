/* AI-authored focused C3a fixture. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../../build/c/bender.c"
static void *key(size_t n) { return (void *) (uintptr_t) (4096 * (n + 1)); }
static void ordered(const BenderNurseryPageEntry *e, void *ctx) {
    size_t *n = ctx;
    assert(e->page == key((*n)--));
}
typedef struct { BenderNurseryPages *t; size_t visits; int alternate; } Walk;
static void remove_visited(const BenderNurseryPageEntry *e, void *ctx) {
    Walk *w = ctx;
    void *page = e->page;
    if (!w->alternate || !(w->visits % 2)) bender_np_remove(w->t, page);
    w->visits++;
}
static void mutation_and_pins(void) {
    BenderNurseryPages t = {0};
    for (size_t i = 0; i < 32; i++)
        bender_np_create(&t, key(i), 1, i ? key(i - 1) : NULL);
    Walk w = {&t, 0, 1};
    bender_np_chain(&t, key(31), remove_visited, &w);
    assert(w.visits == 32 && t.count == 16);
    for (size_t i = 0; i < 32; i++)
        assert(!!bender_np_lookup(&t, key(i)) == !(i % 2));
    w.visits = 0; w.alternate = 0;
    bender_np_chain(&t, bender_np_owner(&t, 1)->head, remove_visited, &w);
    assert(w.visits == 16 && !t.count);
    for (size_t i = 0; i < 8; i++) {
        bender_np_create(&t, key(i), 1, i ? key(i - 1) : NULL);
        BenderNurseryOwner *r = bender_np_owner(&t, 1);
        r->current[i] = key(i); r->alternate[i] = key(i);
    }
    BenderNurseryOwner *r = bender_np_owner(&t, 1);
    for (size_t i = 0; i < 8; i++) {
        pid_t pid = fork(); assert(pid >= 0);
        if (!pid) { bender_np_remove(&t, key(i)); _exit(0); }
        int status; pid_t waited;
        do { waited = waitpid(pid, &status, 0); } while (waited < 0 && errno == EINTR);
        assert(waited == pid && WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
        bender_np_remove_teardown(&t, key(i));
        for (size_t j = 0; j < 8; j++) {
            assert(r->current[j] == (j <= i ? NULL : key(j)));
            assert(r->alternate[j] == (j <= i ? NULL : key(j)));
        }
    }
    bender_np_clear(&t);
}
static void trim_reuse(void) {
    BenderSlabState *saved = bender_vm.slab_state;
    bender_vm.slab_state = NULL;
    BenderSlabState *ss = bender_slab_state();
    if (ss->arena_on) {
        BenderSlabPage *page, *reused;
        BenderGCObject *slot = bender_slab_alloc(0, &page);
        assert(slot && page && page->live == 1 && page->cursor);
        bender_np_create(&ss->nursery_pages, page, 42, NULL);
        bender_np_owner(&ss->nursery_pages, 42)->alternate[0] = page;
        bender_gc_release_on(ss, slot, page);
        assert(page->live == 0);
        ss->cur[0] = NULL;
        page->cursor = 0;
        bender_slab_trim_pages(ss);
        assert(bender_arena_page_is_free(&ss->arena, page));
        assert(!bender_np_lookup(&ss->nursery_pages, page));
        slot = bender_slab_alloc(0, &reused);
        assert(slot && reused == page);
        assert(!bender_np_lookup(&ss->nursery_pages, reused));
        bender_np_create(&ss->nursery_pages, reused, 43, NULL);
        bender_np_owner(&ss->nursery_pages, 43)->alternate[0] = reused;
        assert(bender_np_lookup(&ss->nursery_pages, reused)->owner == 43);
        puts("trim/reuse: PASS");
    } else {
        puts("trim/reuse: skipped (arena off)");
    }
    bender_slab_free_pages();
    bender_free(ss);
    bender_vm.slab_state = saved;
}
/* Routing fixture deliberately uses the slab seam: no census or reclaim
 * policy is changed by C3a-2. Real empty-page trim exercises splice hooks. */
static void routing(void) {
    BenderSlabState *saved = bender_vm.slab_state;
    BenderFiber *saved_fiber = bender_vm.fiber;
    BenderFiber f = {0};
    f.gc_owner = 4242;
    f.gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    bender_vm.slab_state = NULL;
    bender_vm.fiber = &f;
    setenv("BENDER_NURSERY", "pages", 1);
    BenderSlabState *ss = bender_slab_state();
    BenderSlabPage *first = NULL, *last = NULL;
    for (int round = 0; round < 128; round++) {
        BenderSlabPage *p, *a;
        void *x = bender_slab_alloc_typed(0, &p, BENDER_MEMORY_TUPLE);
        BenderNurseryOwner *r = bender_np_owner(&ss->nursery_pages, f.gc_owner);
        assert(x && r && r->current[0] == p && p == f.nursery_cur_listed[0]);
        assert(p->cursor && p->owner == f.gc_owner && !p->mixed);
        assert(bender_np_lookup(&ss->nursery_pages, p)->state == BENDER_NP_OPEN);
        if (!first) first = p;
        if (last && last != p) {
            assert(!last->cursor);
            assert(bender_np_lookup(&ss->nursery_pages, last)->state == BENDER_NP_SEALED);
            assert(bender_np_lookup(&ss->nursery_pages, p)->next == last);
        }
        last = p;
        x = bender_slab_alloc_typed(0, &a, BENDER_MEMORY_TABLE);
        assert(x && a != p && r->alternate[0] == a);
        assert(a->cursor && a->owner == f.gc_owner && !a->mixed);
        assert(!bender_np_lookup(&ss->nursery_pages, a));
    }
    BenderNurseryOwner *r = bender_np_owner(&ss->nursery_pages, f.gc_owner);
    assert(r->head == last && r->tail == first && first != last);
    /* Repeated rollovers with dead sealed head/middle pages. Trim removes
     * real pages and must keep both directions and endpoints consistent. */
    for (int round = 0; round < 64; round++) {
        BenderSlabPage *p;
        for (int i = 0; i < 256; i++)
            assert(bender_slab_alloc_typed(0, &p, BENDER_MEMORY_STRING));
        void *head = r->head;
        BenderNurseryPageEntry *e = bender_np_lookup(&ss->nursery_pages, head);
        void *next = e->next;
        size_t count = 0;
        while (next) {
            e = bender_np_lookup(&ss->nursery_pages, next);
            BenderSlabPage *dead = next;
            next = e->next;
            assert(!dead->cursor);
            dead->live = 0;
            count++;
        }
        if (ss->arena_on) {
            bender_slab_trim_pages(ss);
            assert(ss->nursery_pages.count == 1);
            assert(r->head == head && r->tail == head);
            assert(!bender_np_lookup(&ss->nursery_pages, head)->next);
        }
        (void) count;
    }
    /* AI-authored: pinning detaches an OPEN page without losing its listed
     * fiber cursor. A following allocation must not reopen that shared page. */
    BenderSlabPage *pinned = r->current[0];
    void *pinned_obj = BENDER_SLAB_SLOTS(pinned);
    bender_gc_pin_obj_shared(pinned_obj);
    assert(pinned->mixed && !bender_np_lookup(&ss->nursery_pages, pinned));
    assert(!r->current[0] && pinned->cursor);
    BenderSlabPage *replacement;
    assert(bender_slab_alloc_typed(0, &replacement, BENDER_MEMORY_TUPLE));
    assert(replacement != pinned && !pinned->cursor);
    assert(r->current[0] == replacement && f.nursery_cur_listed[0] == replacement);
    BenderSlabPage *alternate = r->alternate[0];
    BenderSlabPage *current = r->current[0];
    bender_fiber_drop_cursors(&f);
    assert(!bender_np_owner(&ss->nursery_pages, f.gc_owner));
#ifdef BENDER_NP_TEST_LEAK_PIN
    /* Strip synthetic live counts: the verifier must reject an orphan pin,
     * not a deliberately unlisted fixture object. */
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++)
        for (BenderSlabPage *p = ss->pages[cls]; p; p = p->next) p->live = 0;
    bender_slab_live_verify("orphan-alternate");
    abort(); /* A surviving orphan must never be accepted. */
#endif
    assert(!alternate->cursor && alternate->age == BENDER_SLAB_OLD_AGE);
    assert(!current->cursor && current->age == BENDER_SLAB_OLD_AGE);
    assert(bender_np_lookup(&ss->nursery_pages, current)->state == BENDER_NP_RETIRED_LISTED);
    assert(!f.nursery_cur_listed[0]);
    bender_vm.fiber = saved_fiber;
    bender_slab_free_pages();
    bender_free(ss);
    bender_vm.slab_state = saved;
    unsetenv("BENDER_NURSERY");
    puts("nursery routing: PASS");
}
/* AI-authored: synthetic slab objects are not on GC lists. Zero only their
 * live counters so the real cursor verifier can check the pin accounting. */
static void verify_cursors(BenderSlabState *ss, const char *where) {
    for (int i = 0; i < BENDER_SLAB_NCLASSES; i++)
        for (BenderSlabPage *p = ss->pages[i]; p; p = p->next) p->live = 0;
    bender_slab_live_verify(where);
}
static void mixed_alternate_order(int eligible_first) {
    BenderSlabState *saved = bender_vm.slab_state;
    BenderFiber *saved_fiber = bender_vm.fiber;
    BenderFiber f = {0};
    BenderFiber *fibers[] = {&f};
    f.gc_owner = 8123; f.gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    bender_vm.slab_state = NULL; bender_vm.fiber = &f;
    setenv("BENDER_NURSERY", "pages", 1);
    BenderSlabState *ss = bender_slab_state();
    ss->fibers = fibers; ss->fibers_count = 1;
    BenderSlabPage *nursery, *alternate, *got;
    assert(bender_slab_alloc_typed(0, &nursery, BENDER_MEMORY_TUPLE));
    assert(bender_slab_alloc_typed(0, &alternate, BENDER_MEMORY_TABLE));
    BenderNurseryOwner *r = bender_np_owner(&ss->nursery_pages, f.gc_owner);
    assert(r && r->alternate[0] == alternate && alternate->cursor);
    verify_cursors(ss, "before-mixed");
    bender_gc_pin_obj_shared(BENDER_SLAB_SLOTS(nursery));
    assert(!r->current[0] && nursery->mixed && nursery->cursor);
    verify_cursors(ss, "after-mixed");
    if (eligible_first) {
        assert(bender_slab_alloc_typed(0, &got, BENDER_MEMORY_TUPLE));
        assert(got != nursery && r->current[0] == got);
    } else {
        assert(bender_slab_alloc_typed(0, &got, BENDER_MEMORY_TABLE));
    }
    assert(r->alternate[0] == alternate && alternate->cursor);
    assert(!nursery->cursor);
    verify_cursors(ss, "after-first");
    if (eligible_first)
        assert(bender_slab_alloc_typed(0, &got, BENDER_MEMORY_TABLE));
    else
        assert(bender_slab_alloc_typed(0, &got, BENDER_MEMORY_TUPLE));
    assert(r->alternate[0] == alternate && alternate->cursor);
    verify_cursors(ss, "after-second");
    bender_fiber_drop_cursors(&f);
    assert(!alternate->cursor && !f.nursery_cur_listed[0]);
    verify_cursors(ss, "after-fiber-death");
    ss->fibers = NULL; ss->fibers_count = 0;
    bender_vm.fiber = saved_fiber;
    bender_slab_free_pages(); bender_free(ss); bender_vm.slab_state = saved;
    unsetenv("BENDER_NURSERY");
}
/* AI-authored regression: an established nursery owner must still pop
 * ordinary slots, even from another owner's non-tracked strict page. */
static int ordinary_reuse(int on) {
    BenderSlabState *saved = bender_vm.slab_state;
    BenderFiber *saved_fiber = bender_vm.fiber;
    BenderFiber strict = {0}, ordinary = {0};
    strict.gc_owner = 6001; strict.heap_strict = 1;
    ordinary.gc_owner = 6002; ordinary.gc_total_bytes = BENDER_SLAB_PAGE_SIZE;
    bender_vm.slab_state = NULL;
    if (on) setenv("BENDER_NURSERY", "pages", 1);
    else unsetenv("BENDER_NURSERY");
    BenderSlabState *ss = bender_slab_state();
    bender_vm.fiber = &ordinary;
    BenderSlabPage *seed;
    assert(bender_slab_alloc_typed(7, &seed, BENDER_MEMORY_TUPLE));
    bender_vm.fiber = &strict;
    BenderSlabPage *page;
    BenderGCObject *dead = bender_slab_alloc_typed(0, &page, BENDER_MEMORY_ARRAY);
    assert(!bender_np_lookup(&ss->nursery_pages, page));
    bender_gc_release_on(ss, dead, page);
    /* Equivalent to a foreign strict requester surrendering this slot. */
    assert(ss->strict_free[0] == dead);
    ss->strict_free[0] = dead->data.next;
    dead->data.next = ss->young_free[0]; ss->young_free[0] = dead;
    bender_vm.fiber = &ordinary;
    BenderSlabPage *got;
    assert(bender_slab_alloc_typed(0, &got, BENDER_MEMORY_ARRAY) == dead);
    assert(got == page && page->mixed);
    /* A sustained ordinary workload must not grow a new page each round. */
    for (int round = 0; round < 32; round++) {
        BenderGCObject *objects[256]; BenderSlabPage *pages[256];
        for (int i = 0; i < 256; i++)
            objects[i] = bender_slab_alloc_typed(0, &pages[i], BENDER_MEMORY_ARRAY);
        for (int i = 0; i < 256; i++) bender_gc_release_on(ss, objects[i], pages[i]);
    }
    int count = 0;
    for (BenderSlabPage *p = ss->pages[0]; p; p = p->next) count++;
    bender_fiber_drop_cursors(&ordinary); bender_fiber_drop_cursors(&strict);
    bender_vm.fiber = saved_fiber;
    bender_slab_free_pages(); bender_free(ss); bender_vm.slab_state = saved;
    unsetenv("BENDER_NURSERY");
    return count;
}
/* AI-authored B3a generation, rehash, stale-address and registry fixtures. */
static void generations(void) {
    BenderNurseryPages t = {0};
    uint64_t previous = 0;
    for (size_t i = 0; i < 64; i++) {
        bender_np_create(&t, key(i), 1, i ? key(i - 1) : NULL);
        uint64_t g = bender_np_lookup(&t, key(i))->generation;
        assert(g > previous); previous = g;
    }
    bender_np_summary_begin(&t, 1); t.summary_valid = 1;
    assert(bender_np_generation_evidence(&t));
    assert(bender_np_registry_evidence(&t));
    BenderNurseryPageEntry *e = bender_np_lookup(&t, key(0));
    e->observed_generation--;
    assert(!bender_np_generation_evidence(&t));
    e->observed_generation = e->generation;
    uint64_t g = e->generation;
    bender_np_transition(&t, key(0), BENDER_NP_SEALED);
    bender_np_empty(&t, key(0), 0);
    assert(bender_np_take_empty(&t, bender_np_owner(&t, 1), 0) == key(0));
    assert(e->generation > g);
    g = e->generation;
    bender_np_transition(&t, key(0), BENDER_NP_RETIRED);
    assert(e->generation > g && !bender_np_generation_evidence(&t));
    bender_np_remove(&t, key(0));
    bender_np_create(&t, key(0), 1, bender_np_owner(&t, 1)->head);
    assert(bender_np_lookup(&t, key(0))->generation > previous);
    previous = t.generation_clock;
    bender_np_clear(&t);
    bender_np_create(&t, key(0), 1, NULL);
    assert(bender_np_lookup(&t, key(0))->generation > previous);
    t.generation_clock = UINT64_MAX;
    bender_np_invalidate_page(&t, key(0));
    bender_np_summary_begin(&t, 2); t.summary_valid = 1;
    assert(t.generation_exhausted && !bender_np_generation_evidence(&t));
    assert(!bender_np_lookup(&t, key(0))->generation);
    bender_np_clear(&t);
    bender_np_create(&t, key(0), 1, NULL);
    assert(!bender_np_lookup(&t, key(0))->generation);
    bender_np_clear(&t);
}
int main(void) {
    generations();
    assert(ordinary_reuse(0) == ordinary_reuse(1));
    puts("ordinary reuse/footprint: PASS");
    routing();
    mixed_alternate_order(0);
    mixed_alternate_order(1);
    signal(SIGCHLD, SIG_DFL);
    mutation_and_pins();
    BenderNurseryPages t = {0};
    assert(!bender_np_lookup(&t, key(0)) && !bender_np_bytes(&t));
    for (size_t i = 0; i < 100000; i++)
        bender_np_create(&t, key(i), 7, i ? key(i - 1) : NULL);
    assert(t.count == 100000);
    assert(bender_np_bytes(&t) == t.capacity * bender_np_entry_bytes() +
           t.owner_capacity * sizeof(*t.owners) + sizeof(BenderNurseryOwner));
    BenderNurseryOwner *record = bender_np_owner(&t, 7);
    assert(record && record->head == key(99999) && record->tail == key(0));
    for (size_t i = 0; i < 100000; i++) {
        BenderNurseryPageEntry *e = bender_np_lookup(&t, key(i));
        assert(e && e->owner == 7 && e->state == BENDER_NP_OPEN);
    }
    size_t n = 99999;
    bender_np_chain(&t, key(n), ordered, &n);
    assert(n == SIZE_MAX);
    bender_np_transition(&t, key(0), BENDER_NP_SEALED);
    assert(bender_np_lookup(&t, key(0))->state == BENDER_NP_SEALED);
    bender_np_transition(&t, key(0), BENDER_NP_RETIRED);
    bender_np_transition(&t, key(0), BENDER_NP_RETIRED_LISTED);
    pid_t pid = fork(); assert(pid >= 0);
    if (!pid) { bender_np_transition(&t, key(0), BENDER_NP_OPEN); _exit(0); }
    int status; pid_t waited;
    do { waited = waitpid(pid, &status, 0); } while (waited < 0 && errno == EINTR);
    assert(waited == pid);
    assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    for (size_t i = 0; i < 100000; i += 2) bender_np_remove(&t, key(i));
    for (size_t i = 0; i < 100000; i++) assert(!!bender_np_lookup(&t, key(i)) == (i % 2));
    assert(record == bender_np_owner(&t, 7));
    assert(record->head == key(99999) && record->tail == key(1));
    bender_np_remove(&t, key(99999)); /* head */
    bender_np_remove(&t, key(1)); /* tail */
    assert(record->head == key(99997) && record->tail == key(3));
    /* Deterministic permutation: 7919 is coprime to 100000. Check both
     * links after each removal, then perform a complete final walk. */
    for (size_t i = 0; i < 100000; i++) {
        size_t j = (i * 7919) % 100000;
        BenderNurseryPageEntry *e = bender_np_lookup(&t, key(j));
        if (!e || j % 7 == 0) continue;
        void *prev = e->prev, *next = e->next;
        bender_np_remove(&t, key(j));
        if (prev) assert(bender_np_lookup(&t, prev)->next == next);
        else assert(record->head == next);
        if (next) assert(bender_np_lookup(&t, next)->prev == prev);
        else assert(record->tail == prev);
    }
    size_t seen = 0;
    void *previous = NULL;
    for (void *p = record->head; p;) {
        BenderNurseryPageEntry *e = bender_np_lookup(&t, p);
        assert(e && e->record == record && e->prev == previous);
        previous = p; p = e->next; seen++;
    }
    assert(seen == t.count && previous == record->tail);
    record->current[7] = record->head;
    record->alternate[7] = key(100001);
    bender_np_retire_owner(&t, 7);
    assert(!bender_np_owner(&t, 7) && !t.owner_count);
    for (size_t i = 0; i < 100000; i++) {
        BenderNurseryPageEntry *e = bender_np_lookup(&t, key(i));
        if (e) assert(e->state == BENDER_NP_RETIRED_LISTED &&
                      !e->record && !e->next && !e->prev);
    }
    /* Grow both indexes while retaining stable owner references. */
    for (size_t i = 0; i < 1000; i++)
        bender_np_create(&t, key(100000 + i), (uint32_t) (100 + i), NULL);
    BenderNurseryOwner *stable = bender_np_owner(&t, 100);
    for (size_t i = 1000; i < 2000; i++)
        bender_np_create(&t, key(100000 + i), (uint32_t) (100 + i), NULL);
    assert(stable == bender_np_owner(&t, 100));
    bender_np_remove(&t, key(100000));
    assert(!stable->head && !stable->tail);
    bender_np_retire_owner(&t, 100);
    assert(!bender_np_owner(&t, 100));
    printf("owner record bytes: %zu\n", sizeof(BenderNurseryOwner));
    bender_np_clear(&t);
    assert(!t.owners && !t.owner_count && !t.owner_capacity);
    assert(!t.slots && !t.count && !t.capacity && !bender_np_bytes(&t));
    bender_init();
    trim_reuse();
    BenderSlabState *ss = bender_slab_state();
    void *p = bender_slab_page_alloc(ss); assert(p);
    bender_np_create(&ss->nursery_pages, p, 1, NULL);
    bender_slab_page_free(ss, p);
    assert(!bender_np_lookup(&ss->nursery_pages, p));
    /* Synthetic metadata also must be cleared, not just entries in pages[]. */
    bender_np_create(&ss->nursery_pages, key(0), 1, NULL);
    BenderSlabState empty;
    memset(&empty, 0, sizeof(empty));
    bender_np_create(&empty.nursery_pages, key(1), 1, NULL);
    bender_vm.slab_state = &empty;
    bender_slab_free_pages();
    assert(!empty.nursery_pages.slots && !empty.nursery_pages.count);
    bender_vm.slab_state = ss;
    bender_deinit();
    puts("nursery pages: PASS (100000 entries)");
    return 0;
}
