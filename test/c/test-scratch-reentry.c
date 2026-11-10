/* Exercise callbacks that grow, reenter, collect, panic and yield while a
 * string builder owns scratch. Also retain old results across later borrows.
 * Uses only the public C API, so it runs with ordinary and ASan archives. */
#include <bender.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int legacy;
static BenderCFunction string_fn;
static BenderFunction *yield_fn;
static int mode;
static void render(void *p, BenderBuffer *b) {
    (void) p;
    /* The old GC destination is not rooted by its constructor. Explicitly
     * root only that path for this forced-collection callback control. The
     * optimized stack destination must NEVER be wrapped/rooted as a value. */
    if (legacy) bender_gcroot(bender_wrap_buffer(b));
    bender_buffer_push_cstring(b, "outer-");
    Bender args[2] = {bender_cstringv("inner-"), bender_wrap_integer(42)};
    Bender nested = string_fn(2, args);
    assert(!strcmp((const char *) bender_unwrap_string(nested), "inner-42"));
    /* Force GC with the outer destination still borrowed. */
    bender_collect();
    if (mode == 1) bender_panic("scratch panic");
    if (mode == 2) bender_call(yield_fn, 0, NULL);
    for (int i = 0; i < 8192; i++) bender_buffer_push_u8(b, 'x');
    bender_buffer_push_cstring(b, "-end");
    if (legacy) bender_gcunroot(bender_wrap_buffer(b));
}
static const BenderAbstractType type = {.name = "scratch-test", .tostring = render};
static Bender make(int32_t argc, Bender *argv) {
    (void) argc; (void) argv;
    return bender_wrap_abstract(bender_abstract(&type, 1));
}
int main(void) {
    legacy = getenv("BENDER_SCRATCH_BUFFERS") && !strcmp(getenv("BENDER_SCRATCH_BUFFERS"), "0");
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender val;
    bender_resolve(env, bender_csymbol("string"), &val);
    string_fn = bender_unwrap_cfunction(val);
    assert(!bender_dostring(env, "(fn [] (yield :borrowed))", "yield-fn", &val));
    yield_fn = bender_unwrap_function(val);
    bender_gcroot(val);
    bender_def(env, "scratch-object", bender_wrap_cfunction(make), NULL);
    /* Retain full strings, then hammer the same fiber cache. */
    assert(!bender_dostring(env,
        "(def keep (string (scratch-object))) "
        "(assert (= 8202 (length keep))) "
        "(repeat 100 (string/format \"%V:%v:%q\" 17 :k [:a 2])) "
        "(assert (string/has-prefix? \"outer-\" keep)) "
        "(assert (string/has-suffix? \"-end\" keep))", "nested", NULL));
    mode = 1;
    assert(!bender_dostring(env,
        "(repeat 20 (assert (= :caught (try (string (scratch-object)) ([e] :caught)))))",
        "panic", NULL));
    mode = 0;
    assert(!bender_dostring(env, "(assert (= 8202 (length (string (scratch-object)))))", "recover", NULL));
    mode = 2;
    assert(!bender_dostring(env,
        "(def f (fiber/new (fn [] (string (scratch-object))))) "
        "(assert (= :borrowed (resume f))) "
        "(repeat 50 (string/format \"other-fiber:%d\" 42)) "
        "(gccollect) "
        "(def result (resume f)) "
        "(assert (= 8202 (length result))) "
        "(assert (string/has-prefix? \"outer-\" result)) "
        "(assert (string/has-suffix? \"-end\" result))", "yield", NULL));
    bender_deinit();
    puts("scratch reentry/GC/panic/yield/retained-result ok");
    return 0;
}
