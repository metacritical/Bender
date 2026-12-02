/* AI-authored coverage for collection while the C loader compiles a form. */
#include <bender.h>
#include <assert.h>

int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    Bender keep = bender_wrap_table(env);
    bender_gcroot(keep);
    assert(!bender_dostring(env,
                           "(defmacro collecting [x] (gccollect) x)",
                           "loader-macro", NULL));
    for (int i = 0; i < 32; ++i) {
        Bender result;
        assert(!bender_dostring(env,
                               "(let [[a [b c]] [(collecting 7) [(collecting 11) (collecting 13)]]]"
                               " (+ a (* b c)))",
                               "loader-form", &result));
        assert(bender_checktype(result, BENDER_NUMBER));
        assert(bender_unwrap_number(result) == 150.0);
    }
    bender_gcunroot(keep);
    bender_deinit();
    return 0;
}
