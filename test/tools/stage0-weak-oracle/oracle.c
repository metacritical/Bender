/* AI-authored GC calibration, not a publication correctness test. */
#include "state.h"
#include "gc.h"
#include <stdio.h>
#include <stdlib.h>

static void check(int ok, const char *what) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); exit(1); }
}
/* Only the holder and weak array escape. No B address is returned, logged,
 * rooted separately, retained in diagnostics, or inspected after collection. */
static void setup(BenderArray *holder, BenderArray *weak) {
    BenderArray *b = bender_array(1);
    bender_array_push(b, bender_wrap_integer(731));
    bender_array_push(holder, bender_wrap_array(b));
    bender_array_push(weak, bender_wrap_array(b));
}
static int present(BenderArray *weak) {
    /* Only examine the immediate tag. Never unwrap or dereference a referent. */
    return !bender_checktype(weak->data[0], BENDER_NIL);
}
int main(void) {
    check(!bender_init(), "init");
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender fn;
    check(!bender_dostring(env, "(fn [] nil)", "oracle-fiber", &fn), "compile fiber");
    bender_gcroot(fn);
    BenderFiber *fiber = bender_fiber(bender_unwrap_function(fn), 16, 0, NULL);
    bender_gcroot(bender_wrap_fiber(fiber));
    BenderArray *holder = bender_array(1), *weak = bender_array_weak(1);
    bender_gcroot(bender_wrap_array(holder));
    bender_gcroot(bender_wrap_array(weak));
    setup(holder, weak);
    check(present(weak), "initial weak entry");
    bender_collect_minor();
    check(present(weak), "strong holder across minor");
    bender_collect_fiber_minor(fiber);
    int kind = bender_fiber_minor_last_kind;
    check(present(weak), "strong holder across fiber minor");
    bender_collect();
    check(present(weak), "strong holder across major positive control");
    /* Remove the sole deliberate strong edge. C locals are not GC roots under
     * this runtime's explicit root API; no claims about generated VM slots. */
    holder->data[0] = bender_wrap_nil();
    bender_collect_minor();
    int after_minor = present(weak);
    bender_collect_fiber_minor(fiber);
    int after_fiber = present(weak);
    bender_collect();
    check(!present(weak), "weak entry cleared after unrooted major");
    bender_collect();
    check(!present(weak), "clearing remains stable");
    printf("ok minor_present=%d fiber_present=%d fiber_kind=%d\n", after_minor, after_fiber, kind);
    bender_deinit();
    return 0;
}
