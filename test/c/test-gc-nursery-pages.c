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
static void trim_reuse(void) {
    BenderSlabState *saved = bender_vm.slab_state;
    bender_vm.slab_state = NULL;
    BenderSlabState *ss = bender_slab_state();
    if (ss->arena_on) {
        BenderSlabPage *page, *reused;
        BenderGCObject *slot = bender_slab_alloc(0, &page);
        assert(slot && page && page->live == 1 && page->cursor);
        bender_np_create(&ss->nursery_pages, page, 42, NULL, page);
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
        bender_np_create(&ss->nursery_pages, reused, 43, NULL, reused);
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
    BenderNurseryPages t = {0};
    assert(!bender_np_lookup(&t, key(0)) && !bender_np_bytes(&t));
    for (size_t i = 0; i < 100000; i++)
        bender_np_create(&t, key(i), 7, i ? key(i - 1) : NULL, key(0));
    assert(t.count == 100000);
    assert(bender_np_bytes(&t) == t.capacity * bender_np_entry_bytes());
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
    bender_np_clear(&t);
    assert(!t.slots && !t.count && !t.capacity && !bender_np_bytes(&t));
    bender_init();
    trim_reuse();
    BenderSlabState *ss = bender_slab_state();
    void *p = bender_slab_page_alloc(ss); assert(p);
    bender_np_create(&ss->nursery_pages, p, 1, NULL, p);
    bender_slab_page_free(ss, p);
    assert(!bender_np_lookup(&ss->nursery_pages, p));
    /* Synthetic metadata also must be cleared, not just entries in pages[]. */
    bender_np_create(&ss->nursery_pages, key(0), 1, NULL, key(0));
    BenderSlabState empty;
    memset(&empty, 0, sizeof(empty));
    bender_np_create(&empty.nursery_pages, key(1), 1, NULL, key(1));
    bender_vm.slab_state = &empty;
    bender_slab_free_pages();
    assert(!empty.nursery_pages.slots && !empty.nursery_pages.count);
    bender_vm.slab_state = ss;
    bender_deinit();
    puts("nursery pages: PASS (100000 entries)");
    return 0;
}
