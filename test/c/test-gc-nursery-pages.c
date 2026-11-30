/* AI-authored focused C3a fixture. */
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
int main(void) {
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
