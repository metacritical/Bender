/* AI-authored G1 Step 5 test (docs/internals/gc-generational-step5-design.md
 * sections 2, 3 and 6, commits 5.1-5.3). Built against the full
 * amalgamation: make test-gc-gen-barrier
 *
 * Nothing tenures before Step 5.4, so each case forges the OLD bit on a
 * listed (non-young) container, stores a non-old value through one store
 * path and checks that the container was logged (REMEMBERED, in the log,
 * V1 green). It then clears the forged bits and the log before anything can
 * collect. Each mutant (-DBENDER_GEN_TEST_...) drops one rule and must make
 * this program fail. A build with -DBENDER_GEN_TEST_REM_CAP=8 runs the
 * overflow case instead of the growth case. */
#include GEN_BARRIER_AMALGAMATION
#include <assert.h>

static int checks;

#define CHECK(cond, ...) do { \
        if (!(cond)) { \
            fprintf(stderr, "test-gc-gen-barrier: "); \
            fprintf(stderr, __VA_ARGS__); \
            fprintf(stderr, " (line %d)\n", __LINE__); \
            exit(1); \
        } \
        checks++; \
    } while (0)

static BenderSlabState *slab(void) {
    return (BenderSlabState *) bender_vm.slab_state;
}

/* Promote everything rooted so far to the listed heap. */
static void settle(void) {
    bender_collect();
}

static void forge_old(BenderGCObject *h) {
    CHECK(!(h->flags & BENDER_MEM_YOUNG), "forged container %p is young", (void *) h);
    h->flags |= BENDER_MEM_OLD;
}

/* Clear the forged bits and empty the log. */
static void unforge(BenderGCObject *h) {
    h->flags &= ~(BENDER_MEM_OLD | BENDER_MEM_REMEMBERED);
    bender_gc_rem_drop();
    slab()->rem_overflow = 0;
}

static void expect_logged(BenderGCObject *h, const char *path) {
    CHECK(h->flags & BENDER_MEM_REMEMBERED, "%s: old container not remembered", path);
    CHECK(slab()->rem_count == 1 && slab()->rem[0] == h, "%s: log holds %zu entries", path,
          slab()->rem_count);
    CHECK(0 == bender_gen_verify_object(h, path), "%s: V1 rejects the container", path);
    CHECK(0 == bender_gen_verify_log(path), "%s: V1 rejects the log", path);
}

static Bender fresh(void) {
    return bender_wrap_array(bender_array(1));
}

static BenderTable *env;

static Bender core(const char *name) {
    Bender b = bender_table_get(env, bender_csymbolv(name));
    return bender_get(b, bender_ckeywordv("value"));
}

static Bender run(const char *src) {
    Bender out = bender_wrap_nil();
    CHECK(0 == bender_dostring(env, src, "test-gc-gen-barrier", &out), "eval %s", src);
    return out;
}

static Bender call(Bender fn, int32_t argc, const Bender *argv) {
    Bender out = bender_wrap_nil();
    CHECK(BENDER_SIGNAL_OK == bender_pcall(bender_unwrap_function(fn), argc, argv, &out, NULL), "pcall");
    return out;
}

static void test_array_paths(void) {
    BenderArray *a = bender_array(8);
    bender_array_push(a, bender_wrap_nil());
    bender_gcroot(bender_wrap_array(a));
    settle();
    forge_old(&a->gc);
    bender_array_push(a, fresh());
    expect_logged(&a->gc, "array push");
    unforge(&a->gc);
    forge_old(&a->gc);
    bender_put(bender_wrap_array(a), bender_wrap_integer(0), fresh());
    expect_logged(&a->gc, "array put");
    unforge(&a->gc);
    forge_old(&a->gc);
    CHECK(bender_native_array_put_fast(bender_wrap_array(a), bender_wrap_integer(0), fresh()) != 0,
          "native array put refused");
    expect_logged(&a->gc, "native array put");
    unforge(&a->gc);
    /* An old value needs no record. */
    BenderArray *b = bender_array(1);
    bender_gcroot(bender_wrap_array(b));
    settle();
    forge_old(&a->gc);
    b->gc.flags |= BENDER_MEM_OLD;
    bender_array_push(a, bender_wrap_array(b));
    CHECK(!(a->gc.flags & BENDER_MEM_REMEMBERED) && 0 == slab()->rem_count, "old value logged");
    unforge(&b->gc);
    unforge(&a->gc);
    /* The public barrier after a raw store (design 2.3 item 3); without it
     * V1 rejects the holder. */
    forge_old(&a->gc);
    Bender v = fresh();
    a->data[0] = v;
    CHECK(1 == bender_gen_verify_object(&a->gc, "expected"), "V1 missed an unbarriered raw store");
    bender_gc_write_barrier(a, v);
    expect_logged(&a->gc, "public barrier");
    unforge(&a->gc);
    bender_gcunroot(bender_wrap_array(b));
    bender_gcunroot(bender_wrap_array(a));
}

static void test_table_paths(void) {
    BenderTable *t = bender_table(4);
    bender_gcroot(bender_wrap_table(t));
    forge_old(&t->gc);
    bender_table_put(t, bender_ckeywordv("k"), fresh());
    expect_logged(&t->gc, "table put");
    unforge(&t->gc);
    forge_old(&t->gc);
    bender_put(bender_wrap_table(t), bender_ckeywordv("k"), fresh());
    expect_logged(&t->gc, "put on a table");
    unforge(&t->gc);
    forge_old(&t->gc);
    CHECK(bender_native_table_put_fast(bender_wrap_table(t), bender_ckeywordv("k"), fresh()) != 0,
          "native table put refused");
    expect_logged(&t->gc, "native table put");
    unforge(&t->gc);
    forge_old(&t->gc);
    BenderKV *kv = bender_table_find(t, bender_ckeywordv("k"));
    bender_native_table_kv_set(t, kv, bender_ckeywordv("k"), fresh());
    expect_logged(&t->gc, "native table kv set");
    unforge(&t->gc);
    forge_old(&t->gc);
    Bender sp[2] = {bender_wrap_table(t), bender_wrap_table(bender_table(0))};
    bender_unwrap_cfunction(core("table/setproto"))(2, sp);
    expect_logged(&t->gc, "table/setproto");
    t->proto = NULL;
    unforge(&t->gc);
    /* bender_table_put_raw through bender_gc_touch (marshal memo, profiles). */
    forge_old(&t->gc);
    bender_table_put_raw(t, bender_ckeywordv("raw"), fresh());
    expect_logged(&t->gc, "raw table put");
    unforge(&t->gc);
    bender_gcunroot(bender_wrap_table(t));
}

static void test_record_path(void) {
    static const char *const lr[] = {"l", "r"};
    static const uint8_t vv[] = {BENDER_RECORD_KIND_VALUE, BENDER_RECORD_KIND_VALUE};
    size_t lens[2] = {1, 1};
    const char *err = NULL;
    const BenderRecordType *d = bender_record_intern("test", 4, "GenPair", 7, 2, lr, lens, vv, &err);
    CHECK(NULL != d, "record intern: %s", err ? err : "?");
    Bender args[2] = {bender_wrap_nil(), bender_wrap_nil()};
    Bender r = bender_record_new(d, 2, args);
    bender_gcroot(r);
    settle();
    BenderGCObject *h = bender_abstract_gcobject(bender_unwrap_abstract(r));
    forge_old(h);
    bender_put(r, bender_ckeywordv("l"), fresh());
    expect_logged(h, "record put");
    unforge(h);
    bender_gcunroot(r);
}

/* JOP_SET_UPVALUE on a detached environment (design 2.3 item 4). */
static void test_upvalue(void) {
    Bender mk = run("(fn [] (var x nil) (fn [v] (set x v) x))");
    bender_gcroot(mk);
    Bender setter = call(mk, 0, NULL);
    bender_gcroot(setter);
    settle();
    BenderFunction *fn = bender_unwrap_function(setter);
    CHECK(fn->def->environments_length >= 1, "closure has no environment");
    BenderFuncEnv *env = fn->envs[0];
    CHECK(env->offset == 0, "environment not detached (offset %d)", (int) env->offset);
    forge_old(&env->gc);
    Bender v = fresh();
    call(setter, 1, &v);
    expect_logged(&env->gc, "set upvalue");
    unforge(&env->gc);
    bender_gcunroot(setter);
    bender_gcunroot(mk);
}

static Bender cfun_forge(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    bender_unwrap_array(argv[0])->gc.flags |= BENDER_MEM_OLD;
    return argv[0];
}

/* JOP_MAKE_SCRATCH_TUPLE reuse (design 2.3 item 1): the first execution
 * builds the scratch array, the forge call makes it old, the second copies
 * the window into it. */
static void test_scratch(void) {
    Bender f = run("(asm '{:arity 2 :slotcount 4 :bytecode @[(ldn 2) (push 0) (mkscr 3 2) "
                   "(push 3) (call 3 1) (push 0) (mkscr 3 2) (ret 3)]})");
    bender_gcroot(f);
    Bender argv[2] = {fresh(), bender_wrap_cfunction(cfun_forge)};
    Bender out = call(f, 2, argv);
    CHECK(bender_checktype(out, BENDER_ARRAY), "scratch tuple is not an array");
    BenderArray *a = bender_unwrap_array(out);
    expect_logged(&a->gc, "scratch tuple");
    unforge(&a->gc);
    bender_gcunroot(f);
}

/* The log: growth past the initial capacity, or, with a pinned cap, the
 * overflow rules of design 3.2. */
static void test_log(void) {
    enum { N = 1500 };
    BenderArray *holders = bender_array(N);
    bender_gcroot(bender_wrap_array(holders));
    for (int i = 0; i < N; i++) bender_array_push(holders, bender_wrap_table(bender_table(1)));
    settle();
#ifdef BENDER_GEN_TEST_REM_CAP
    int n = BENDER_GEN_TEST_REM_CAP + 1;
#else
    int n = N;
#endif
    for (int i = 0; i < n; i++) {
        BenderTable *t = bender_unwrap_table(holders->data[i]);
        forge_old(&t->gc);
        bender_table_put(t, bender_ckeywordv("k"), fresh());
    }
#ifdef BENDER_GEN_TEST_REM_CAP
    BenderTable *last = bender_unwrap_table(holders->data[n - 1]);
    CHECK(slab()->rem_overflow, "the cap did not overflow the log");
    CHECK(slab()->rem_count == (size_t) BENDER_GEN_TEST_REM_CAP, "log holds %zu", slab()->rem_count);
    CHECK(!(last->gc.flags & BENDER_MEM_REMEMBERED), "a failed append left REMEMBERED set");
    /* While overflowed nothing is logged. */
    BenderTable *extra = bender_unwrap_table(holders->data[n]);
    forge_old(&extra->gc);
    bender_table_put(extra, bender_ckeywordv("k"), fresh());
    CHECK(!(extra->gc.flags & BENDER_MEM_REMEMBERED), "logged while overflowed");
    unforge(&extra->gc);
#else
    CHECK(!slab()->rem_overflow && slab()->rem_count == (size_t) N, "log holds %zu", slab()->rem_count);
    CHECK(0 == bender_gen_verify_log("growth"), "V1 rejects the grown log");
#endif
    for (int i = 0; i < n; i++) unforge(&bender_unwrap_table(holders->data[i])->gc);
    bender_gcunroot(bender_wrap_array(holders));
}

/* The end-of-minor filter (design 3.3) and bender_gc_holder_has_young. */
static void test_filter(void) {
    BenderArray *keep = bender_array(1);
    BenderArray *drop = bender_array(1);
    BenderArray *child = bender_array(1);
    bender_gcroot(bender_wrap_array(keep));
    bender_gcroot(bender_wrap_array(drop));
    bender_gcroot(bender_wrap_array(child));
    settle();
    forge_old(&keep->gc);
    forge_old(&drop->gc);
    bender_array_push(keep, fresh());
    bender_array_push(drop, bender_wrap_array(child));
    CHECK(slab()->rem_count == 2, "both holders logged");
    child->gc.flags |= BENDER_MEM_OLD; /* drop's only child is now old */
    CHECK(bender_gc_holder_has_young(&keep->gc) && !bender_gc_holder_has_young(&drop->gc), "has_young");
    size_t n = 0;
    BenderGCObject **work = bender_gc_rem_detach(&n);
    CHECK(n == 2 && slab()->rem_count == 0 && slab()->rem_detached, "detach");
    bender_gc_rem_filter(work, n);
    CHECK(!slab()->rem_detached, "the filter left the log detached");
    CHECK(slab()->rem_count == 1 && slab()->rem[0] == &keep->gc, "the filter kept %zu", slab()->rem_count);
    CHECK((keep->gc.flags & BENDER_MEM_REMEMBERED) && !(drop->gc.flags & BENDER_MEM_REMEMBERED), "filter bits");
    unforge(&child->gc);
    unforge(&drop->gc);
    unforge(&keep->gc);
    bender_gcunroot(bender_wrap_array(child));
    bender_gcunroot(bender_wrap_array(drop));
    bender_gcunroot(bender_wrap_array(keep));
}

/* V2: a non-old child of an old object must be stamped. Outside a
 * collection the test picks an epoch nothing carries. */
static void test_complete(void) {
    BenderArray *a = bender_array(1);
    BenderArray *c = bender_array(1);
    bender_gcroot(bender_wrap_array(a));
    bender_gcroot(bender_wrap_array(c));
    settle();
    CHECK(NULL == slab()->old_lists[0] && NULL == slab()->old_lists[1], "old lists not empty before 5.4");
    bender_array_push(a, bender_wrap_array(c));
    int32_t saved_epoch = bender_gc_epoch;
    bender_gc_epoch = 9;
    a->gc.flags |= BENDER_MEM_OLD | BENDER_MEM_REMEMBERED;
    /* Walk a as an old object through the V2 old pass (it is on no old
     * list before Step 5.4). */
    BenderGenV2 v = { NULL, 0 };
    bender_gen_v2_old_cb(&a->gc, &v);
    CHECK(v.bad == 1, "V2 missed an unstamped child of an old holder (%d)", v.bad);
    bender_gc_mark(c);
    v.bad = 0;
    bender_gen_v2_old_cb(&a->gc, &v);
    CHECK(v.bad == 0, "V2 rejects a stamped child");
    c->gc.flags &= ~BENDER_MEM_EPOCH_MASK;
    bender_gc_epoch = saved_epoch;
    a->gc.flags &= ~(BENDER_MEM_OLD | BENDER_MEM_REMEMBERED);
    bender_gcunroot(bender_wrap_array(c));
    bender_gcunroot(bender_wrap_array(a));
}

int main(void) {
    assert(!bender_init());
    env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    test_array_paths();
    test_table_paths();
    test_record_path();
    test_upvalue();
    test_scratch();
    test_log();
    test_filter();
    test_complete();
    bender_gen_verify_invariant("end");
    bender_collect();
    printf("gc gen barrier: %d checks, arena=%s\n", checks,
           getenv("BENDER_GC_ARENA") ? getenv("BENDER_GC_ARENA") : "default");
    bender_deinit();
    return 0;
}
