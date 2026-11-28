/* A scoped minor must not leave a mark stamp that a later collection can
 * mistake for "marked now".
 *
 *   cc -O1 -g -Isrc/include -Isrc/conf -Isrc/core \
 *      test/c/test-gc-scoped-stale-stamp.c build/libbender.a -lm -lpthread -ldl
 *
 * Marking stamps a 4-bit epoch (1..15) into each header; bender_mark
 * early-returns on a block whose stamp equals the current epoch. Sweeps zero
 * the stamps of the lists they walk, and majors pre-clear every listed
 * stamp. A fiber-scoped minor sweeps only its own lists, so a block on the
 * GLOBAL lists that it marks keeps that stamp. If no other collection marks
 * or sweeps that block before the epoch comes round again (14 collections
 * later), the stale stamp reads as "already marked", the block's children
 * are not traversed, and a scoped sweep frees a young child that is still
 * reachable.
 *
 * Shape: X is a host-born (global-listed, owner-0 page) array, rooted only
 * in vm.roots, which scoped minors do not mark. Y is a young abstract on a
 * page owned by fiber A, filed on A's lists, stored into X: the owner-0
 * barrier rule records X in A's xfb bucket, which is the only path by which
 * A's scoped minor reaches Y. Between A's minors, fiber B runs k scoped
 * minors that never reach X, for k = 0..29. One k makes A's next epoch
 * equal to X's stale stamp. Y's finalizer must never run while X holds it.
 */
#include "state.h"
#include "gc.h"
#include "proc.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef BENDER_FIBER_GCX
#define ATTACH(f) bender_fiber_gc_attach(f)
#define OWNER(f) ((f)->gcx->gc_owner)
#define LISTS(f) ((f)->gcx->heap_lists)
#else
#define ATTACH(f) ((void) 0)
#define OWNER(f) ((f)->gc_owner)
#define LISTS(f) ((f)->heap_lists)
#endif

/* Swept blocks go through quarantine before their finalizer runs, so
 * "freed" is detected as "no longer on the owner's lists". */
static int listed_on(BenderFiber *f, void *obj) {
    for (int k = 0; k < 3; k++)
        for (BenderGCObject *cur = LISTS(f)[k]; cur; cur = cur->data.next)
            if ((void *) cur == obj) return 1;
    return 0;
}

static void *target = NULL;
static int target_freed = 0;
static int y_gc(void *p, size_t l) {
    (void) l;
    if (p == target) target_freed = 1;
    return 0;
}
static const BenderAbstractType y_type = {"test/stale-y", y_gc, NULL, BENDER_ATEND_GCMARK};

typedef struct {
    BenderFiber *fiber;
    BenderProcess *proc;
} Fixture;

static Fixture fixture(BenderFunction *fn) {
    Fixture fx;
    fx.fiber = bender_fiber(fn, 16, 0, NULL);
    bender_gcroot(bender_wrap_fiber(fx.fiber));
    fx.proc = bender_abstract(&bender_proc_type, sizeof(BenderProcess));
    memset(fx.proc, 0, sizeof(*fx.proc));
    fx.proc->exit_reason = bender_wrap_nil();
    fx.proc->fiber = fx.fiber;
    bender_gcroot(bender_wrap_abstract(fx.proc));
    fx.fiber->proc = fx.proc;
    ATTACH(fx.fiber);
    return fx;
}

static void release(Fixture *fx) {
    fx->fiber->proc = NULL;
    bender_gcunroot(bender_wrap_abstract(fx->proc));
    bender_gcunroot(bender_wrap_fiber(fx->fiber));
}

/* Unrooted owned garbage: gives B's minor a candidate so it does real work
 * (and takes an epoch), without reaching X. */
static void garbage(BenderFiber *owner, int n) {
    BenderFiber *saved = bender_vm.gc_alloc_ctx;
    bender_vm.gc_alloc_ctx = owner;
    for (int i = 0; i < n; i++) (void) bender_array(3);
    bender_vm.gc_alloc_ctx = saved;
}

int main(void) {
    bender_init();
    if (bender_gc_scoped_mode() == BENDER_GC_SCOPED_GLOBAL) {
        puts("skip stale-stamp: global mode has no scoped sweep");
        bender_deinit();
        return 0;
    }
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender value;
    assert(0 == bender_dostring(env, "(fn [] nil)", "stale-stamp", &value));
    bender_gcroot(value);
    BenderFunction *fn = bender_unwrap_function(value);
    /* No global collection may run during the test: it would zero X's stamp. */
    bender_vm.gc_interval = (uint32_t) 0xFFFFFFFFu;

    Fixture a = fixture(fn);
    Fixture b = fixture(fn);
    garbage(b.fiber, 4096); /* B claims owned pages */

    /* Y: young, on a page A owns outright, filed on A's lists. */
    BenderFiber *saved = bender_vm.gc_alloc_ctx;
    bender_vm.gc_alloc_ctx = a.fiber;
    void *y = NULL;
    for (int i = 0; i < 100000 && NULL == y; i++) {
        void *cand = bender_abstract(&y_type, 16);
        uint32_t owner;
        int mixed, old;
        if (bender_gc_page_info(cand, &owner, &mixed, &old) && owner == OWNER(a.fiber) &&
                !mixed && !old) {
            y = cand;
        }
    }
    bender_vm.gc_alloc_ctx = saved;
    assert(NULL != y);
    target = y;

    /* X: host-born array on an owner-0 page, rooted only in vm.roots. */
    /* (A host birth can bump into the shared construction page A claimed
     * above and read A-owned; retry until X sits on an owner-0 page.) */
    BenderFiber *sf = bender_vm.fiber;
    bender_vm.fiber = NULL;
    BenderArray *x = NULL;
    for (int i = 0; i < 100000 && NULL == x; i++) {
        BenderArray *cand = bender_array(4);
        uint32_t owner;
        int mixed, old;
        if (bender_gc_page_info(cand, &owner, &mixed, &old) && (0 == owner || mixed) && !old)
            x = cand;
    }
    bender_vm.fiber = sf;
    assert(NULL != x);
    bender_gcroot(bender_wrap_array(x));
    bender_array_push(x, bender_wrap_abstract(y));

    /* Only a minor that does scoped work takes an epoch
     * (bender_fiber_minor_last_kind == 2); count exactly k of them. */
    int failed_k = -1, a_work = 0, b_tries = 0;
    for (int k = 0; k < 30 && failed_k < 0; k++) {
        bender_collect_fiber_minor(a.fiber);
        if (2 == bender_fiber_minor_last_kind) a_work++;
        if (target_freed || !listed_on(a.fiber, bender_abstract_head(y))) {
            failed_k = k;
            break;
        }
        for (int j = 0; j < k;) {
            garbage(b.fiber, 64);
            bender_collect_fiber_minor(b.fiber);
            if (2 == bender_fiber_minor_last_kind) j++;
            assert(++b_tries < 100000);
        }
    }
    fprintf(stderr, "stale-stamp: A work minors %d of 30\n", a_work);
    if (failed_k >= 0) {
        /* X now holds a freed value: drop it before any later collection. */
        x->count = 0;
        bender_deinit();
        fprintf(stderr, "stale-stamp: A's scoped minor freed a young value X still holds "
                "(round %d: 14 epoch-taking minors since A's last)\n", failed_k);
        return 1;
    }
    x->count = 0;
    release(&a);
    release(&b);
    bender_collect();
    bender_deinit();
    puts("stale-stamp: ok");
    return 0;
}
