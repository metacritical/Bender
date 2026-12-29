/* AI-authored regression: NARROW retains pruning even in global minors. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"

static int callbacks;
static int opaque_mark(void *p, size_t n) {
    (void)p; (void)n;
    callbacks++;
    bender_mark(bender_wrap_nil());
    return 0;
}
static const BenderAbstractType opaque = {.name = "test/oracle", .gcmark = opaque_mark};

int main(void) {
    assert(!bender_init());
    BenderArray *a = bender_array(1);
    bender_array_push(a, bender_wrap_abstract(bender_abstract(&opaque, 0)));
    bender_gcroot(bender_wrap_array(a));
    bender_collect();
    assert(callbacks == 1);
    BenderSlabPage *p = bender_slab_page_for(a);
    assert(p);
    p->age = BENDER_SLAB_OLD_AGE;
    p->dirty = 0;
    bender_collect_minor();
    assert(callbacks == 1); /* The old clean array really was pruned. */
    bender_deinit();
    puts("narrow global minor OK");
    return 0;
}
