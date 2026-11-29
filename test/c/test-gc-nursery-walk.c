/* AI-authored focused completeness and mutation fixture. */
#include <assert.h>
#ifndef NURSERY_WALK_SOURCE
#define NURSERY_WALK_SOURCE "../../build/c/bender.c"
#endif
#include NURSERY_WALK_SOURCE
static Bender opaque_value;
static int callbacks;
static int opaque_mark(void *p, size_t n) {
    (void)p; (void)n; callbacks++; bender_mark(opaque_value); return 0;
}
static const BenderAbstractType opaque = {.name="test/oracle", .gcmark=opaque_mark};
int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender result;
    assert(!bender_dostring(env,
        "(do (def a @[(string \"array-only\")]) "
        "(def t @{:key (string \"table-only\")}) "
        "(def closure ((fn [x] (fn [] x)) (string \"env-only\"))) "
        "(def f (fiber/new (fn [] (yield (string \"stack-only\"))))) "
        "(resume f) (gccollect) @[a t closure f])", "oracle", &result));
    bender_gcroot(result);
    BenderArray *weak = bender_array_weak(2);
    bender_array_push(weak, bender_wrap_array(bender_array(0)));
    bender_gcroot(bender_wrap_array(weak));
    BenderTable *weak_tables[3] = {bender_table_weakk(2), bender_table_weakv(2), bender_table_weakkv(2)};
    for (int i = 0; i < 3; i++) {
        bender_table_put(weak_tables[i], bender_wrap_array(bender_array(0)), bender_wrap_array(bender_array(0)));
        bender_gcroot(bender_wrap_table(weak_tables[i]));
    }
    opaque_value = bender_wrap_array(bender_array(0));
    void *a = bender_abstract(&opaque, 0);
    bender_gcroot(bender_wrap_abstract(a));
    bender_collect();
    assert(callbacks == 1);
    bender_collect_minor();
    assert(callbacks == 2);
    /* Cross the compact mark epoch rollover while retaining object addresses. */
    for (int i = 0; i < 20; i++) bender_collect();
    bender_deinit();
    puts("nursery oracle fixture OK"); return 0;
}
