/* AI-authored C3a-3 side-state classification and verifier mutation fixture. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../../build/c/bender.c"
int main(void) {
    setenv("BENDER_NURSERY", "pages", 1);
    setenv("BENDER_HEAP_VERIFY", "1", 1);
    assert(!bender_init());
    BenderTuple t = bender_tuple_n(NULL, 0);
    BenderGCObject *h = (BenderGCObject *)bender_tuple_head(t);
    BenderSlabPage *p = bender_slab_page_for(h);
    BenderSlabState *ss = bender_vm.slab_state;
    uint32_t owner = p->owner; int mixed = p->mixed;
    p->owner = 123; p->mixed = 0;
    bender_np_create(&ss->nursery_pages, p, 123, NULL);
    bender_gc_epoch = 1;
    BN_BEGIN();
    BNState *s = bender_vm.nursery_record;
    BNWalk w = {0}; w.state = s; w.owner = 123;
    bender_gc_stamp(h, bender_gc_epoch);
    bn_census(&w); assert(!w.errors && s->census_reasons[8]);
    bender_np_transition(&ss->nursery_pages, p, BENDER_NP_SEALED);
    int cursor = p->cursor; p->cursor = 0;
    memset(s->census_reasons, 0, sizeof(s->census_reasons));
    bn_census(&w); assert(!w.errors && s->census_partition[2] == 1);
    assert(!s->census_reasons[8] && !s->census_reasons[11]);
    bender_np_transition(&ss->nursery_pages, p, BENDER_NP_RETIRED);
    bn_census(&w); assert(s->census_reasons[9]);
    bender_np_transition(&ss->nursery_pages, p, BENDER_NP_RETIRED_LISTED);
    bn_census(&w); assert(s->census_reasons[10]);
    BN_END(); p->cursor = cursor;
    pid_t pid = fork(); assert(pid >= 0);
    if (!pid) {
        bender_np_lookup(&ss->nursery_pages, p)->owner++;
        bender_heap_verify("forced-nursery-owner");
        _exit(0);
    }
    int status; assert(waitpid(pid, &status, 0) == pid);
    assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    bender_np_remove_teardown(&ss->nursery_pages, p);
    p->owner = owner; p->mixed = mixed;
    bender_deinit();
    puts("nursery state census and ownership mutation: PASS");
    return 0;
}
