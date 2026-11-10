/* Standalone amalgam fixture: dirty the NEXT unused arena bump slot, then
 * construct a plain abstract there. This proves birth initialization rather
 * than inspecting an already initialized object. No shipping probe hooks.
 * cc -O2 -g -Isrc/include -Isrc/conf test/c/test-abstract-control-init.c \
 *   -lm -lpthread -ldl -o tmp/test-abstract-control-init
 * BENDER_GC_ARENA=1 tmp/test-abstract-control-init
 * BENDER_GC_ARENA=1 BENDER_ABSTRACT_CTL_INIT=0 tmp/test-abstract-control-init
 */
#include "../../build/c/bender.c"
#include <assert.h>
static const BenderAbstractType control_type = {.name = "test/control-init"};
static void check(BenderAbstractHead *h, int off) {
    printf("controls=%d/%d/%d disabled=%d\n", h->teardown_started,
           h->exported, h->home_gc_authorized, off);
    fflush(stdout);
    assert(h->teardown_started == (off ? 7 : 0));
    assert(h->exported == (off ? 7 : 0));
    assert(h->home_gc_authorized == (off ? 7 : 1));
}
int main(void) {
    assert(!bender_init());
    const char *e = getenv("BENDER_ABSTRACT_CTL_INIT");
    int off = e && !strcmp(e, "0");
    size_t size = sizeof(BenderAbstractHead) + 300;
    int cls = bender_slab_class_for(size);
    void *first = bender_abstract(&control_type, 300);
    BenderSlabPage *page = bender_slab_page_for(bender_abstract_head(first));
    BenderSlabState *ss = bender_vm.slab_state;
    assert(page && BENDER_SLAB_IN_ARENA(ss, page));
    assert((size_t) page->bump + bender_slab_classes[cls] <= BENDER_SLAB_USABLE);
    BenderAbstractHead *next = (void *) ((char *) BENDER_SLAB_SLOTS(page) + page->bump);
    BENDER_SLAB_UNPOISON(next, bender_slab_classes[cls]);
    next->teardown_started = next->exported = next->home_gc_authorized = 7;
    void *plain = bender_abstract(&control_type, 300);
    assert(bender_abstract_head(plain) == next);
    assert(bender_gc_type(next) == BENDER_MEMORY_ABSTRACT);
    check(next, off);
    /* The kill switch must NOT disable the pre-existing threaded contract. */
    void *threaded = bender_abstract_threaded(&control_type, 300);
    check(bender_abstract_head(threaded), 0);
    bender_deinit();
    return 0;
}
