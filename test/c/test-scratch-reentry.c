/* Exercise callbacks that grow, reenter, collect, panic and yield while a
 * string builder owns scratch. Also retain old results across later borrows.
 * This asserts the NEW path. BENDER_SCRATCH_BUFFERS=0 reproduces a pre-existing
 * C API bug: explicit collection frees the unrooted GC destination. */
#include <bender.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static BenderCFunction string_fn;
static BenderFunction *yield_fn;
static int mode;
static void render(void *p, BenderBuffer *b) {
    (void) p;
    bender_buffer_push_cstring(b, "outer-");
    Bender args[2] = {bender_cstringv("inner-"), bender_wrap_integer(42)};
    Bender nested = string_fn(2, args);
    assert(!strcmp((const char *) bender_unwrap_string(nested), "inner-42"));
    bender_collect();
    if (mode == 1) bender_panic("scratch panic");
    if (mode == 2) bender_call(yield_fn, 0, NULL);
    for (int i = 0; i < 8192; i++) bender_buffer_push_u8(b, 'x');
    bender_buffer_push_cstring(b, "-end");
}
/* Rendering an abstract must still call tostring even if the object also
 * exposes a byte view. AI-authored by OpenAI GPT-6.3 Astra. */
static BenderByteView unexpected_bytes(void *p, size_t len) {
    (void) p;
    (void) len;
    assert(0 && "string used the abstract bytes hook");
    return (BenderByteView){(const uint8_t *) "wrong", 5};
}
static const BenderAbstractType type = {
    .name = "scratch-test", .tostring = render, .bytes = unexpected_bytes
};
static Bender make(int32_t argc, Bender *argv) {
    (void) argc; (void) argv;
    return bender_wrap_abstract(bender_abstract(&type, 1));
}
int main(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    Bender val;
    bender_resolve(env, bender_csymbol("string"), &val);
    string_fn = bender_unwrap_cfunction(val);
    /* Foreign buffers include empty views with no backing allocation.
     * AI-authored by OpenAI GPT-6.3 Astra. */
    uint8_t bytes[] = {0, 255, 'a'};
    Bender arg = bender_wrap_buffer(bender_pointer_buffer_unsafe(NULL, 0, 0));
    Bender copy = string_fn(1, &arg);
    assert(bender_checktype(copy, BENDER_STRING));
    assert(!bender_string_length(bender_unwrap_string(copy)));
    arg = bender_wrap_buffer(bender_pointer_buffer_unsafe(bytes, 3, 3));
    copy = string_fn(1, &arg);
    bender_gcroot(copy);
    memset(bytes, 0, sizeof bytes);
    bender_collect();
    assert(bender_string_length(bender_unwrap_string(copy)) == 3);
    assert(!memcmp(bender_unwrap_string(copy), "\0\xff" "a", 4));
    bender_gcunroot(copy);
    assert(!bender_dostring(env, "(fn [] (yield :borrowed))", "yield-fn", &val));
    yield_fn = bender_unwrap_function(val);
    bender_gcroot(val);
    bender_def(env, "scratch-object", bender_wrap_cfunction(make), NULL);
    assert(!bender_dostring(env,
        "(def keep (string (scratch-object))) "
        "(assert (= 8202 (length keep))) "
        "(repeat 100 (string/format \"%V:%v:%q\" 17 :k [:a 2])) "
        "(gccollect) "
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
