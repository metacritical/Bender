/* AI-authored integration: real proc death, exported values and shared pages.
 * No page flags or ownership fields are synthesized by this fixture. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"
int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender result;
    const char *code =
        "(fn [] (def ch (ev/thread-chan 8)) "
        "(repeat 4 (proc/spawn (fn [] "
        "  (def box @[]) "
        "  (repeat 300 (array/push box (tuple (string \"exported\") 42))) "
        "  (ev/give ch box)))) "
        "(def kept @[]) "
        "(repeat 4 (array/push kept (ev/take ch))) "
        "(gccollect) (assert (= 4 (length kept))))";
    assert(!bender_dostring(env, code, "census-real", &result));
    BenderFiber *fiber = bender_fiber(bender_unwrap_function(result), 64, 0, NULL);
    assert(bender_loop_fiber(fiber) == BENDER_SIGNAL_OK);
    size_t owned = 0, shared = 0;
    BenderSlabState *ss = bender_vm.slab_state;
    for (int k = 0; k < BENDER_SLAB_NCLASSES; k++)
        for (BenderSlabPage *p = ss->pages[k]; p; p = p->next) {
            if (p->live && p->owner) owned++;
            if (p->live && p->mixed) shared++;
        }
    assert(owned && shared);
    bender_collect(); /* Runs the independent oracle and physical census. */
    bender_deinit();
    puts("nursery census real proc fixture OK");
    return 0;
}
