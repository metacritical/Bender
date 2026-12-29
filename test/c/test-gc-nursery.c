/* AI-authored step-2 fixture. Expected edges belong to the fixture, not replay. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include "../../build/c/bender.c"
static Bender value;
static BenderFuncDef *raw;
static BenderFiber *shallow;
static int calls, seen[3];
static int mark(void *p, size_t n) {
    (void)p; (void)n; calls++;
    bender_mark(value);
    bender_gc_mark_funcdef_root(raw);
    bender_gc_mark_fiber_shallow(shallow);
    return 0;
}
static const BenderAbstractType type = {.name="test/nursery", .gcmark=mark};
static int empty_mark(void *p, size_t n) { (void)p; (void)n; return 0; }
static const BenderAbstractType empty = {.name="test/empty", .gcmark=empty_mark};
static void event(BenderFiber *f, BenderAsyncEvent e) {
    (void)f;
    if (e == BENDER_ASYNC_EVENT_MARK) mark(NULL, 0);
}
static void emit(const BenderNurseryEdge *e, void *ctx) {
    (void)ctx;
    assert(e->kind <= BN_SHALLOW);
    if (e->kind == BN_VALUE) assert(bender_equals(e->value, value));
    if (e->kind == BN_FUNCDEF) assert(e->raw == raw);
    if (e->kind == BN_SHALLOW) assert(e->raw == shallow);
    seen[e->kind]++;
}
static int check(void *holder, int kind) {
    memset(seen, 0, sizeof seen);
    int n = calls;
    assert(bender_nursery_replay(holder, kind, emit, NULL) == 1);
    assert(n == calls);
    return seen[0] == 1 && seen[1] == 1 && seen[2] == 1;
}
int main(int argc, char **argv) {
    /* AI-authored cap probe: permit control storage, deny the first table. */
    if (argc > 1 && !strcmp(argv[1], "cap")) {
        char cap[32]; snprintf(cap, sizeof cap, "%zu", sizeof(BNState));
        assert(!setenv("BENDER_NURSERY_CAP", cap, 1));
    }
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    Bender fn;
    assert(!bender_dostring(env, "(fn [] nil)", "fixture", &fn));
    raw = bender_unwrap_function(fn)->def;
    shallow = bender_fiber(bender_unwrap_function(fn), 16, 0, NULL);
    BenderFiber *fiber = bender_fiber(bender_unwrap_function(fn), 16, 0, NULL);
    fiber->ev_callback = event;
    value = bender_wrap_string(bender_cstring("fixture-edge"));
    void *a = bender_abstract(&type, 0);
    void *t = bender_abstract_threaded(&type, 0);
    void *missing = bender_abstract(&type, 0);
    void *e = bender_abstract(&empty, 0);
    bender_gc_epoch_next();
    bender_gc_mark_funcdef_root(raw); /* isolate the public raw entry edge */
    bender_nursery_begin();
    bender_mark(bender_wrap_abstract(a));
    bender_mark(bender_wrap_abstract(t));
    bender_mark(bender_wrap_fiber(fiber));
    bender_mark(bender_wrap_abstract(e));
    if (argc > 1 && !strcmp(argv[1], "off")) {
        assert(calls == 3);
        assert(bender_vm.nursery_record == NULL);
    } else if (argc > 1 && !strcmp(argv[1], "cap")) {
        assert(bender_nursery_stats().incomplete);
        assert(bender_nursery_replay(a, 0, emit, NULL) == -1);
    } else {
        assert(calls == 3);
        assert(bender_nursery_replay(missing, 0, emit, NULL) == 0);
        memset(seen, 0, sizeof seen);
        assert(bender_nursery_replay(e, 0, emit, NULL) == 1);
        assert(!seen[0] && !seen[1] && !seen[2]);
        if (!check(a, 0) || !check(t, 0) || !check(fiber, 1)) return 2;
        BenderNurseryStats s = bender_nursery_stats();
        assert(!s.incomplete && s.bytes <= s.cap && s.peak == s.bytes);
    }
    bender_nursery_end();
    fiber->ev_callback = NULL;
    /* No collection can occur while fixture-only pointers are retained. */
    bender_deinit();
    puts("nursery scaffolding fixture OK");
    return 0;
}
