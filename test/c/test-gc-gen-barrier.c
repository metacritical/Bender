/* AI-authored G1 Step 5 test (docs/internals/gc-generational-step5-design.md
 * sections 2, 3, 4 and 6). Built against the full amalgamation:
 * make test-gc-gen-barrier
 *
 * Majors tenure every tenurable survivor (Step 5.4), so each store-path case
 * tenures its holder with bender_collect, stores a non-old value through one
 * path and checks that the holder was logged (REMEMBERED, in the log, V1
 * green). A major resets the log between cases. Further cases run
 * generational minors over old holders (V2 green, values intact), longjmp
 * out of a minor, check the walker against the marker, and cover the weak,
 * root-container and negative-offset-environment rules. Each mutant
 * (-DBENDER_GEN_TEST_...) drops one rule and must make this program fail. A
 * build with -DBENDER_GEN_TEST_REM_CAP=8 runs the overflow case instead. */
#include GEN_BARRIER_AMALGAMATION
#include <assert.h>
#include <setjmp.h>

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

/* A major: tenures everything rooted so far and rebuilds the log. */
static void settle(void) {
    bender_collect();
}

static void expect_old(BenderGCObject *h, const char *what) {
    CHECK(h->flags & BENDER_MEM_OLD, "%s is not old after a major", what);
}

static int in_log(BenderGCObject *h) {
    for (size_t i = 0; i < slab()->rem_count; i++)
        if (slab()->rem[i] == h) return 1;
    return 0;
}

static void expect_logged(BenderGCObject *h, const char *path) {
    CHECK(h->flags & BENDER_MEM_REMEMBERED, "%s: old container not remembered", path);
    CHECK(in_log(h), "%s: the container is not in the log (%zu entries)", path, slab()->rem_count);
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

#ifndef BENDER_GEN_TEST_REM_CAP
static void test_array_paths(void) {
    BenderArray *a = bender_array(8);
    bender_array_push(a, bender_wrap_nil());
    bender_gcroot(bender_wrap_array(a));
    settle();
    expect_old(&a->gc, "array");
    bender_array_push(a, fresh());
    expect_logged(&a->gc, "array push");
    settle();
    bender_put(bender_wrap_array(a), bender_wrap_integer(0), fresh());
    expect_logged(&a->gc, "array put");
    settle();
    CHECK(bender_native_array_put_fast(bender_wrap_array(a), bender_wrap_integer(0), fresh()) != 0,
          "native array put refused");
    expect_logged(&a->gc, "native array put");
    settle();
    /* An old value needs no record. */
    BenderArray *b = bender_array(1);
    bender_gcroot(bender_wrap_array(b));
    settle();
    CHECK(!(a->gc.flags & BENDER_MEM_REMEMBERED), "the major left a holder of old values logged");
    bender_array_push(a, bender_wrap_array(b));
    CHECK(!(a->gc.flags & BENDER_MEM_REMEMBERED) && !in_log(&a->gc), "old value logged");
    /* The public barrier after a raw store (design 2.3 item 3); without it
     * V1 rejects the holder. */
    Bender v = fresh();
    a->data[0] = v;
    CHECK(1 == bender_gen_verify_object(&a->gc, "expected"), "V1 missed an unbarriered raw store");
    bender_gc_write_barrier(a, v);
    expect_logged(&a->gc, "public barrier");
    settle();
    bender_gcunroot(bender_wrap_array(b));
    bender_gcunroot(bender_wrap_array(a));
}

static void test_table_paths(void) {
    BenderTable *t = bender_table(4);
    bender_gcroot(bender_wrap_table(t));
    settle();
    expect_old(&t->gc, "table");
    bender_table_put(t, bender_ckeywordv("k"), fresh());
    expect_logged(&t->gc, "table put");
    settle();
    bender_put(bender_wrap_table(t), bender_ckeywordv("k"), fresh());
    expect_logged(&t->gc, "put on a table");
    settle();
    CHECK(bender_native_table_put_fast(bender_wrap_table(t), bender_ckeywordv("k"), fresh()) != 0,
          "native table put refused");
    expect_logged(&t->gc, "native table put");
    settle();
    BenderKV *kv = bender_table_find(t, bender_ckeywordv("k"));
    bender_native_table_kv_set(t, kv, bender_ckeywordv("k"), fresh());
    expect_logged(&t->gc, "native table kv set");
    settle();
    Bender sp[2] = {bender_wrap_table(t), bender_wrap_table(bender_table(0))};
    bender_unwrap_cfunction(core("table/setproto"))(2, sp);
    expect_logged(&t->gc, "table/setproto");
    t->proto = NULL;
    settle();
    /* bender_table_put_raw through bender_gc_touch (marshal memo, profiles). */
    bender_table_put_raw(t, bender_ckeywordv("raw"), fresh());
    expect_logged(&t->gc, "raw table put");
    settle();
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
    expect_old(h, "record");
    bender_put(r, bender_ckeywordv("l"), fresh());
    expect_logged(h, "record put");
    settle();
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
    BenderFuncEnv *fenv = fn->envs[0];
    CHECK(fenv->offset == 0, "environment not detached (offset %d)", (int) fenv->offset);
    expect_old(&fenv->gc, "detached environment");
    Bender v = fresh();
    call(setter, 1, &v);
    expect_logged(&fenv->gc, "set upvalue");
    settle();
    bender_gcunroot(setter);
    bender_gcunroot(mk);
}

/* The callback between the two scratch-tuple executions runs a major, which
 * tenures the frame-slot array, and returns a value born after it. */
static Bender cfun_tenure(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    bender_collect();
    CHECK(bender_unwrap_array(argv[0])->gc.flags & BENDER_MEM_OLD, "the scratch array is not old");
    return fresh();
}

/* JOP_MAKE_SCRATCH_TUPLE reuse (design 2.3 item 1): the first execution
 * builds the scratch array, the callback tenures it, the second copies a
 * young value into it. */
static void test_scratch(void) {
    Bender f = run("(asm '{:arity 2 :slotcount 4 :bytecode @[(ldn 2) (push 0) (mkscr 3 2) "
                   "(push 3) (call 0 1) (push 0) (mkscr 3 2) (ret 3)]})");
    bender_gcroot(f);
    Bender argv[2] = {fresh(), bender_wrap_cfunction(cfun_tenure)};
    Bender out = call(f, 2, argv);
    CHECK(bender_checktype(out, BENDER_ARRAY), "scratch tuple is not an array");
    BenderArray *a = bender_unwrap_array(out);
    expect_logged(&a->gc, "scratch tuple");
    bender_gcunroot(f);
    settle();
}

/* The log grows past its initial capacity. */
static void test_log_growth(void) {
    enum { N = 1500 };
    BenderArray *holders = bender_array(N);
    bender_gcroot(bender_wrap_array(holders));
    for (int i = 0; i < N; i++) bender_array_push(holders, bender_wrap_table(bender_table(1)));
    settle();
    size_t before = slab()->rem_count;
    for (int i = 0; i < N; i++)
        bender_table_put(bender_unwrap_table(holders->data[i]), bender_ckeywordv("k"), fresh());
    CHECK(!slab()->rem_overflow && slab()->rem_count == before + N, "log holds %zu", slab()->rem_count);
    CHECK(0 == bender_gen_verify_log("growth"), "V1 rejects the grown log");
    bender_gcunroot(bender_wrap_array(holders));
    settle();
}

/* The end-of-minor filter (design 3.3) and bender_gc_holder_has_young. The
 * forged child is unforged before anything collects. */
static void test_filter(void) {
    BenderArray *keep = bender_array(1);
    BenderArray *drop = bender_array(1);
    bender_gcroot(bender_wrap_array(keep));
    bender_gcroot(bender_wrap_array(drop));
    settle();
    BenderArray *child = bender_array(1);
    bender_gcroot(bender_wrap_array(child));
    bender_array_push(keep, fresh());
    bender_array_push(drop, bender_wrap_array(child));
    CHECK(in_log(&keep->gc) && in_log(&drop->gc), "both holders logged");
    child->gc.flags |= BENDER_MEM_OLD; /* drop's only child now reads old */
    CHECK(bender_gc_holder_has_young(&keep->gc) && !bender_gc_holder_has_young(&drop->gc), "has_young");
    bender_gc_rem_detach();
    CHECK(slab()->rem_work_count >= 2 && slab()->rem_count == 0 && slab()->rem_detached, "detach");
    bender_gc_rem_filter();
    CHECK(!slab()->rem_detached && NULL == slab()->rem_work, "the filter left the log detached");
    CHECK(in_log(&keep->gc) && !in_log(&drop->gc), "the filter kept the wrong entries");
    CHECK((keep->gc.flags & BENDER_MEM_REMEMBERED) && !(drop->gc.flags & BENDER_MEM_REMEMBERED), "filter bits");
    child->gc.flags &= ~BENDER_MEM_OLD;
    /* drop holds a non-old child again and is not logged (G is broken, as
     * after an overflow): an overflowed log makes the next major walk every
     * old object, which repairs it. */
    slab()->rem_overflow = 1;
    settle();
    bender_gen_verify_invariant("filter-repair");
    bender_gcunroot(bender_wrap_array(child));
    bender_gcunroot(bender_wrap_array(drop));
    bender_gcunroot(bender_wrap_array(keep));
}

/* V2: a non-old child of an old object must be stamped. Outside a
 * collection the test picks an epoch nothing carries. */
static void test_complete(void) {
    BenderArray *a = bender_array(1);
    bender_gcroot(bender_wrap_array(a));
    settle();
    BenderArray *c = bender_array(1);
    bender_gcroot(bender_wrap_array(c));
    bender_array_push(a, bender_wrap_array(c));
    int32_t saved_epoch = bender_gc_epoch;
    bender_gc_epoch = 9;
    BenderGenV2 v = { NULL, 0 };
    bender_gen_v2_old_cb(&a->gc, &v);
    CHECK(v.bad == 1, "V2 missed an unstamped child of an old holder (%d)", v.bad);
    bender_gc_mark(c);
    v.bad = 0;
    bender_gen_v2_old_cb(&a->gc, &v);
    CHECK(v.bad == 0, "V2 rejects a stamped child");
    c->gc.flags &= ~BENDER_MEM_EPOCH_MASK;
    bender_gc_epoch = saved_epoch;
    bender_gcunroot(bender_wrap_array(c));
    bender_gcunroot(bender_wrap_array(a));
    settle();
}

/* Generational minors over old holders: the log's children and the old
 * C-root containers are traced (V2 runs under BENDER_GC_VERIFY), and the
 * young values survive. */
static void test_minors(void) {
    BenderArray *a = bender_array(2);
    BenderTable *t = bender_table(2);
    bender_gcroot(bender_wrap_array(a));
    bender_gcroot(bender_wrap_table(t));
    if (NULL == bender_vm.top_dyns) bender_vm.top_dyns = bender_table(4);
    bender_table_put(bender_vm.top_dyns, bender_ckeywordv("gen-root"), bender_wrap_nil());
    settle();
    expect_old(&bender_vm.top_dyns->gc, "top_dyns");
    BenderArray *young = bender_array(1);
    bender_array_push(young, bender_wrap_integer(7));
    bender_array_push(a, bender_wrap_array(young));
    Bender sp[2] = {bender_wrap_table(t), bender_wrap_table(bender_table(1))};
    bender_unwrap_cfunction(core("table/setproto"))(2, sp);
    bender_table_put(t->proto, bender_ckeywordv("p"), bender_wrap_integer(8));
    /* A raw store into the old top_dyns, as C roots are mutated: no barrier. */
    BenderKV *kv = bender_table_find(bender_vm.top_dyns, bender_ckeywordv("gen-root"));
    BenderArray *rooted = bender_array(1);
    bender_array_push(rooted, bender_wrap_integer(9));
    kv->value = bender_wrap_array(rooted);
    CHECK(!(bender_vm.top_dyns->gc.flags & BENDER_MEM_REMEMBERED), "the raw store was logged");
    size_t marked0 = slab()->minor_marked;
    bender_collect_minor();
    bender_collect_minor();
    for (int i = 0; i < 2000; i++) (void) bender_array(3);
    bender_collect_minor();
    CHECK(slab()->minor_marked > marked0, "the minors were not generational");
    CHECK(bender_unwrap_integer(young->data[0]) == 7, "the young value of an old array was freed");
    CHECK(NULL != t->proto && bender_unwrap_integer(bender_table_get(t->proto, bender_ckeywordv("p"))) == 8,
          "the young proto of an old table was freed");
    CHECK(bender_unwrap_integer(rooted->data[0]) == 9, "the young value of an old root container was freed");
    bender_gen_verify_invariant("minors");
    /* The OLD stop: a minor does not re-mark an old tree. */
    BenderArray *tree = bender_array(5000);
    bender_gcroot(bender_wrap_array(tree));
    for (int i = 0; i < 5000; i++) bender_array_push(tree, fresh());
    settle();
    marked0 = slab()->minor_marked;
    bender_collect_minor();
    CHECK(slab()->minor_marked - marked0 < 5000, "a minor re-marked an old tree (%zu stamps)",
          slab()->minor_marked - marked0);
    bender_gcunroot(bender_wrap_array(tree));
    kv->value = bender_wrap_nil();
    t->proto = NULL;
    bender_gcunroot(bender_wrap_table(t));
    bender_gcunroot(bender_wrap_array(a));
    settle();
}

/* Minor tenuring (design 4.3-4.5, Step 5.5): a listed object is AGED by its
 * first generational survival and tenured by its second. A holder tenured
 * while it holds a non-old child is logged at tenure; the next minor then
 * traces that child through the log (V1 checks it at the minor's start). */
static void test_minor_tenure(void) {
    BenderArray *holder = bender_array(2);
    bender_gcroot(bender_wrap_array(holder));
    bender_collect_minor();
    CHECK(holder->gc.flags & BENDER_MEM_AGED, "a first survival did not age the holder");
    CHECK(!(holder->gc.flags & BENDER_MEM_OLD), "a first survival tenured the holder");
    BenderArray *child = bender_array(1);
    bender_array_push(child, bender_wrap_integer(5));
    bender_array_push(holder, bender_wrap_array(child));
    bender_collect_minor();
    CHECK(holder->gc.flags & BENDER_MEM_OLD, "a second survival did not tenure the holder");
    CHECK(!(holder->gc.flags & BENDER_MEM_AGED), "a tenured holder kept AGED");
    CHECK(!(child->gc.flags & BENDER_MEM_OLD) && (child->gc.flags & BENDER_MEM_AGED),
          "the child is not aged after its first survival");
    CHECK(in_log(&holder->gc), "a holder tenured with a non-old child is not logged");
    bender_collect_minor();
    for (int i = 0; i < 2000; i++) (void) bender_array(3);
    bender_collect_minor();
    CHECK(child->gc.flags & BENDER_MEM_OLD, "the child was not tenured through the log");
    CHECK(bender_unwrap_integer(child->data[0]) == 5, "the child of a holder tenured at a minor was freed");
    CHECK(!in_log(&holder->gc), "the filter kept a holder of old children");
    bender_gen_verify_invariant("minor-tenure");
    bender_gcunroot(bender_wrap_array(holder));
    settle();
}

/* A weak entry to an old key survives a minor (design 3.5). */
static void test_weak_old(void) {
    BenderArray *key = bender_array(1);
    bender_gcroot(bender_wrap_array(key));
    BenderTable *wk = bender_table_weakk(4);
    bender_gcroot(bender_wrap_table(wk));
    settle();
    expect_old(&key->gc, "weak key");
    bender_table_put(wk, bender_wrap_array(key), bender_wrap_integer(1));
    bender_collect_minor();
    CHECK(bender_checktype(bender_table_get(wk, bender_wrap_array(key)), BENDER_NUMBER),
          "a minor cleared a weak entry to an old key");
    bender_gcunroot(bender_wrap_table(wk));
    bender_gcunroot(bender_wrap_array(key));
}

/* An unmarshalled closure with an on-stack environment held by a tenured
 * table. Unmarshal gives the environment a negative offset, and the first
 * marking validates it against the unmarshalled fiber (offset > 0); either
 * way it is never tenured (HEAP_VERIFY's never-old check), and a minor keeps
 * the closure working. */
static void test_negative_offset_env(void) {
    Bender holder = run("(let [fib (fiber/new (fn [] (var x @[:captured]) (yield (fn [] x)) x))]"
                        " @{:g (unmarshal (marshal (resume fib)))})");
    bender_gcroot(holder);
    settle();
    expect_old((BenderGCObject *) bender_unwrap_table(holder), "closure holder");
    Bender g = bender_table_get(bender_unwrap_table(holder), bender_ckeywordv("g"));
    BenderFuncEnv *fenv = bender_unwrap_function(g)->envs[0];
    CHECK(fenv->offset != 0, "the unmarshalled environment is detached");
    CHECK(!(fenv->gc.flags & BENDER_MEM_OLD), "an attached environment is old");
    bender_collect_minor();
    Bender out = call(g, 0, NULL);
    CHECK(bender_checktype(out, BENDER_ARRAY), "the unmarshalled closure no longer works");
    bender_gcunroot(holder);
    settle();
}

/* The walker against the marker (review: derive the children or test
 * parity): for each object, the set the marker stamps from it equals the
 * walker's transitive closure. */
typedef struct {
    BenderGCObject **items;
    size_t n, cap;
} ObjSet;

static int set_has(ObjSet *s, BenderGCObject *h) {
    for (size_t i = 0; i < s->n; i++) if (s->items[i] == h) return 1;
    return 0;
}

static void set_add(ObjSet *s, BenderGCObject *h) {
    if (set_has(s, h)) return;
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 64;
        s->items = realloc(s->items, s->cap * sizeof(*s->items));
    }
    s->items[s->n++] = h;
}

static int closure_child(void *ctx, BenderGCObject *holder, BenderGCObject *child) {
    (void) holder;
    ObjSet *s = (ObjSet *) ctx;
    if (!set_has(s, child)) {
        set_add(s, child);
        bender_gen_each_child(child, closure_child, s);
    }
    return 0;
}

static void stamped_cb(BenderGCObject *h, void *ctx) {
    if (bender_gc_reachable(h)) set_add((ObjSet *) ctx, h);
}

static void stamped_list(BenderGCObject *m, ObjSet *s) {
    for (; NULL != m; m = m->data.next) stamped_cb(m, s);
}

static void clear_cb(BenderGCObject *h, void *ctx) {
    (void) ctx;
    h->flags &= ~BENDER_MEM_EPOCH_MASK;
}

static void parity_one(const char *what, Bender x) {
    BenderGCObject *root = bender_gc_value_header(x);
    ObjSet walk = {NULL, 0, 0}, mark = {NULL, 0, 0};
    set_add(&walk, root);
    bender_gen_each_child(root, closure_child, &walk);
    int32_t saved = bender_gc_epoch;
    bender_gc_epoch = (saved % 15) + 1;
    depth = BENDER_RECURSION_GUARD;
    bender_mark(x);
    stamped_list((BenderGCObject *) bender_vm.blocks, &mark);
    stamped_list((BenderGCObject *) bender_vm.string_blocks, &mark);
    for (size_t f = 0; f < slab()->fibers_count; f++)
        for (int k = 0; k < 2; k++) stamped_list((BenderGCObject *) slab()->fibers[f]->heap_lists[k], &mark);
    bender_gen_old_foreach(stamped_cb, &mark);
    for (size_t i = 0; i < mark.n; i++) clear_cb(mark.items[i], NULL);
    bender_gc_epoch = saved;
    for (size_t i = 0; i < walk.n; i++)
        CHECK(set_has(&mark, walk.items[i]), "%s: the walker visits %p (type %d), the marker does not",
              what, (void *) walk.items[i], (int) (walk.items[i]->flags & BENDER_MEM_TYPEBITS));
    for (size_t i = 0; i < mark.n; i++)
        CHECK(set_has(&walk, mark.items[i]), "%s: the marker stamps %p (type %d), the walker misses it",
              what, (void *) mark.items[i], (int) (mark.items[i]->flags & BENDER_MEM_TYPEBITS));
    free(walk.items);
    free(mark.items);
}

static void test_parity(void) {
    Bender objs = run("(do (defrecord ParityRec [a b])"
                      " (def proto @{:pk @[\"pv\"]})"
                      " (def t (table/setproto @{:k @\"buf\" @[1] \"v\"} proto))"
                      " (def st (struct/with-proto {:sp @[2]} :x @[3]))"
                      " (def mk (fn [] (var cell @[:cell]) (fn [] (set cell @[:other]) cell)))"
                      " @[@[\"s\" @\"b\" @[4]] [\"tup\" @[5]] t st (mk) (ParityRec @[6] \"r\")])");
    bender_gcroot(objs);
    settle();
    BenderArray *a = bender_unwrap_array(objs);
    static const char *names[] = {"array", "tuple", "table with proto", "struct with proto",
                                  "closure", "record"};
    for (int32_t i = 0; i < a->count; i++) parity_one(names[i], a->data[i]);
    parity_one("funcdef", bender_wrap_function(bender_unwrap_function(a->data[4])));
    bender_gcunroot(objs);
}

/* A longjmp out of a generational minor (review item 1): the detached log
 * stays in ss, and the next collection must be a major. The gcmark hook of
 * an armed abstract leaves the minor during its marking. */
static jmp_buf escape;
static int armed;
static int escape_mark(void *p, size_t len) {
    (void) p;
    (void) len;
    if (armed) {
        armed = 0;
        longjmp(escape, 1);
    }
    return 0;
}
static const BenderAbstractType escape_type = {"test/gen-escape", NULL, escape_mark, BENDER_ATEND_GCMARK};

static void test_longjmp(void) {
    BenderArray *holder = bender_array(1);
    bender_gcroot(bender_wrap_array(holder));
    Bender ab = bender_wrap_abstract(bender_abstract(&escape_type, 8));
    bender_gcroot(ab);
    settle();
    expect_old(&holder->gc, "holder");
    BenderArray *young = bender_array(1);
    bender_array_push(young, bender_wrap_integer(11));
    bender_array_push(holder, bender_wrap_array(young));
    CHECK(in_log(&holder->gc), "holder logged");
    size_t roots = bender_vm.root_count;
    int depth_saved = bender_stamp_log_depth;
    armed = 1;
    if (!setjmp(escape)) {
        bender_collect_minor();
        CHECK(0, "the armed minor returned");
    }
    /* The state a recovery would restore; the collector itself cannot. */
    bender_vm.gc_active = 0;
    bender_vm.gc_mark_phase = 0;
    bender_vm.gc_minor_phase = 0;
    bender_vm.root_count = roots;
    bender_stamp_log_depth = depth_saved;
    bender_clear_all_reachable_bits();
    CHECK(slab()->rem_detached && NULL != slab()->rem_work, "the detached work list is lost");
    size_t marked0 = slab()->minor_marked;
    bender_collect_minor();
    CHECK(!slab()->rem_detached && NULL == slab()->rem_work, "the next collection did not reset the log");
    CHECK(slab()->minor_marked == marked0, "the next collection ran as a minor");
    CHECK(young->gc.flags & BENDER_MEM_OLD, "the next collection did not tenure (not a major)");
    CHECK(bender_unwrap_integer(young->data[0]) == 11, "the young value was freed");
    bender_gen_verify_invariant("after-longjmp");
    bender_gcunroot(ab);
    bender_gcunroot(bender_wrap_array(holder));
}

/* A longjmp out of a major (review fix 1): the major dropped the log at its
 * entry, so the next collection must be a major again, with a full rebuild,
 * and the verifiers stay green. */
static void test_major_longjmp(void) {
    BenderArray *holder = bender_array(1);
    bender_gcroot(bender_wrap_array(holder));
    Bender ab = bender_wrap_abstract(bender_abstract(&escape_type, 8));
    bender_gcroot(ab);
    settle();
    expect_old(&holder->gc, "holder");
    BenderArray *young = bender_array(1);
    bender_array_push(young, bender_wrap_integer(13));
    bender_array_push(holder, bender_wrap_array(young));
    CHECK(in_log(&holder->gc), "holder logged");
    size_t roots = bender_vm.root_count;
    int depth_saved = bender_stamp_log_depth;
    armed = 1;
    if (!setjmp(escape)) {
        bender_collect();
        CHECK(0, "the armed major returned");
    }
    bender_vm.gc_active = 0;
    bender_vm.gc_mark_phase = 0;
    bender_vm.gc_minor_phase = 0;
    bender_vm.root_count = roots;
    bender_stamp_log_depth = depth_saved;
    bender_clear_all_reachable_bits();
    CHECK(slab()->rem_detached, "a major left mid-way does not force the next one");
    CHECK(0 == slab()->rem_count, "the major did not drop the log");
    size_t marked0 = slab()->minor_marked;
    bender_collect_minor();
    CHECK(!slab()->rem_detached, "the next collection did not complete a major");
    CHECK(slab()->minor_marked == marked0, "the next collection ran as a minor");
    CHECK(young->gc.flags & BENDER_MEM_OLD, "the next collection did not tenure (not a major)");
    CHECK(bender_unwrap_integer(young->data[0]) == 13, "the young value was freed");
    bender_gen_verify_invariant("after-major-longjmp");
    bender_collect_minor(); /* V1 at entry, V2 after marking (BENDER_GC_VERIFY) */
    CHECK(bender_unwrap_integer(young->data[0]) == 13, "the value was freed by the following minor");
    bender_gcunroot(ab);
    bender_gcunroot(bender_wrap_array(holder));
}
#endif

#ifdef BENDER_GEN_TEST_REM_CAP
/* The overflow rules of design 3.2 with the cap pinned to 8. */
static void test_log_overflow(void) {
    enum { N = 16 };
    BenderArray *holders = bender_array(N);
    bender_gcroot(bender_wrap_array(holders));
    for (int i = 0; i < N; i++) bender_array_push(holders, bender_wrap_table(bender_table(1)));
    settle();
    /* Empty the log so the stores below overflow it (the rebuild may have
     * overflowed already on the runtime's own sticky holders). The log is
     * then incomplete, which the overflow below makes the next collection
     * repair. */
    for (size_t i = 0; i < slab()->rem_count; i++) slab()->rem[i]->flags &= ~BENDER_MEM_REMEMBERED;
    slab()->rem_count = 0;
    slab()->rem_overflow = 0;
    int n = BENDER_GEN_TEST_REM_CAP + 1;
    for (int i = 0; i < n; i++)
        bender_table_put(bender_unwrap_table(holders->data[i]), bender_ckeywordv("k"), fresh());
    BenderTable *last = bender_unwrap_table(holders->data[n - 1]);
    CHECK(slab()->rem_overflow, "the cap did not overflow the log");
    CHECK(slab()->rem_count <= (size_t) BENDER_GEN_TEST_REM_CAP, "log holds %zu", slab()->rem_count);
    CHECK(!(last->gc.flags & BENDER_MEM_REMEMBERED), "a failed append left REMEMBERED set");
    BenderTable *extra = bender_unwrap_table(holders->data[n]);
    bender_table_put(extra, bender_ckeywordv("k"), fresh());
    CHECK(!(extra->gc.flags & BENDER_MEM_REMEMBERED), "logged while overflowed");
    /* An overflowed log turns the next minor, entered directly, into a major:
     * the values stored above are tenured, and none was freed. */
    BenderFiber *f = bender_fiber(bender_unwrap_function(run("(fn [] nil)")), 16, 0, NULL);
    bender_gcroot(bender_wrap_fiber(f));
    bender_collect_fiber_minor(f);
    Bender v = bender_table_get(last, bender_ckeywordv("k"));
    CHECK(bender_checktype(v, BENDER_ARRAY), "the value of an unlogged old holder was freed");
    CHECK(bender_unwrap_array(v)->gc.flags & BENDER_MEM_OLD, "the overflowed minor was not a major");
    bender_gcunroot(bender_wrap_fiber(f));
    bender_gcunroot(bender_wrap_array(holders));
}
#endif

int main(void) {
    assert(!bender_init());
    env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
#ifdef BENDER_GEN_TEST_REM_CAP
    test_log_overflow();
#else
    test_array_paths();
    test_table_paths();
    test_record_path();
    test_upvalue();
    test_scratch();
    test_log_growth();
    test_filter();
    test_complete();
    test_minors();
    test_minor_tenure();
    test_weak_old();
    test_negative_offset_env();
    test_parity();
    test_longjmp();
    test_major_longjmp();
    bender_gen_verify_invariant("end");
#endif
    bender_collect();
    printf("gc gen barrier: %d checks, arena=%s\n", checks,
           getenv("BENDER_GC_ARENA") ? getenv("BENDER_GC_ARENA") : "default");
    bender_deinit();
    return 0;
}
