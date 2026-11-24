/* AI-authored cross-executable fiber wire-format fixture. */
#include "state.h"
#include "fiber.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BenderTable *env;
static BenderFiber *fresh(const char *source) {
    Bender value;
    assert(!bender_dostring(env, source, "wire-fixture", &value));
    bender_gcroot(value);
    BenderFiber *f = bender_fiber(bender_unwrap_function(value), 64, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    return f;
}
static BenderFiber *fixture(const char *name) {
    const char *source = "(fn [] 42)";
    if (!strcmp(name, "suspended") || !strcmp(name, "child"))
        source = "(fn [] (yield 7) 42)";
    if (!strcmp(name, "multiframe"))
        source = "(fn [] (def g (fn [] (yield 7) 10)) (def x (g)) (+ x 32))";
    if (!strcmp(name, "parked"))
        source = "(fn [] (def f (fn [x y] x)) (def r (f 123 456)) r)";
    BenderFiber *f = fresh(source);
    Bender out;
    if (!strcmp(name, "parked")) {
        bender_vm.quantum = 1; bender_vm.quantum_inherit = 1;
        assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_INTERRUPT);
        assert((*bender_fiber_frame(f)->pc & 127) == JOP_CALL);
        assert(f->stacktop - f->stackstart == 2);
        assert(bender_equals(f->data[f->stackstart], bender_wrap_integer(123)));
        /* Distinct trailing fields make a shifted legacy parse observable. */
        f->env = bender_table(0);
        bender_table_put(f->env, bender_ckeywordv("sentinel"), bender_wrap_integer(789));
        f->child = fresh("(fn [] 99)");
        f->last_value = bender_wrap_integer(321);
    } else if (strcmp(name, "fresh")) {
        assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_YIELD);
        if (!strcmp(name, "multiframe")) assert(bender_fiber_frame(f)->prevframe);
        if (!strcmp(name, "child")) f->child = fresh("(fn [] 99)");
    }
    if (strcmp(name, "parked")) assert(f->stacktop == f->stackstart);
    return f;
}
static void write_fixture(const char *name, const char *path) {
    BenderFiber *f = fixture(name);
    BenderBuffer *b = bender_buffer(0);
    bender_marshal(b, bender_wrap_fiber(f), NULL, 0);
    assert(b->data[0] == (!strcmp(name, "parked") ?
#ifdef NEW_READER
        235
#else
        204
#endif
        : 204));
    FILE *file = fopen(path, "wb"); assert(file);
    assert(fwrite(b->data, 1, b->count, file) == (size_t)b->count);
    assert(!fclose(file));
}
static void read_fixture(const char *name, const char *path) {
    FILE *file = fopen(path, "rb"); assert(file);
    assert(!fseek(file, 0, SEEK_END)); long size = ftell(file); assert(size > 0);
    rewind(file); uint8_t *bytes = malloc((size_t)size); assert(bytes);
    assert(fread(bytes, 1, (size_t)size, file) == (size_t)size); fclose(file);
    if (!strcmp(name, "reject")) {
        assert(bytes[0] == 235);
        BenderTryState state; BenderSignal signal = bender_try(&state);
        if (!signal) (void)bender_unmarshal(bytes, size, 0, NULL, NULL);
        bender_restore(&state);
        assert(signal == BENDER_SIGNAL_ERROR);
        puts("baseline rejected actual new tag 235"); free(bytes); return;
    }
    Bender value = bender_unmarshal(bytes, size, 0, NULL, NULL);
    assert(bender_checktype(value, BENDER_FIBER));
    BenderFiber *f = bender_unwrap_fiber(value);
    if (!strcmp(name, "parked")) {
        assert(bytes[0] == 204);
        assert(f->stacktop - f->stackstart == 2);
        assert(bender_checktype(f->data[f->stackstart], BENDER_NIL));
        assert(bender_checktype(f->data[f->stackstart + 1], BENDER_NIL));
        assert(f->env && f->child);
        assert(bender_equals(bender_get(bender_wrap_table(f->env), bender_ckeywordv("sentinel")), bender_wrap_integer(789)));
        assert(bender_equals(f->last_value, bender_wrap_integer(321)));
        assert(f->child->stacktop == f->child->stackstart);
        assert(bender_fiber_status(f->child) == BENDER_STATUS_NEW);
    } else {
        assert(f->stacktop == f->stackstart);
        if (!strcmp(name, "multiframe")) assert(bender_fiber_frame(f)->prevframe);
        if (!strcmp(name, "child")) assert(f->child);
        /* The synthetic child fixture checks serialization, not resume semantics. */
        if (strcmp(name, "child")) {
            Bender out; bender_vm.quantum = 0;
            assert(bender_continue(f, bender_wrap_nil(), &out) == BENDER_SIGNAL_OK);
            assert(bender_equals(out, bender_wrap_integer(42)));
        }
    }
    printf("decoded %s\n", name); free(bytes);
}
int main(int argc, char **argv) {
    assert(argc == 4); bender_init(); bender_vm.quantum = 0;
    env = bender_core_env(NULL); bender_gcroot(bender_wrap_table(env));
    if (!strcmp(argv[1], "write")) write_fixture(argv[2], argv[3]);
    else { assert(!strcmp(argv[1], "read")); read_fixture(argv[2], argv[3]); }
    bender_deinit(); return 0;
}
