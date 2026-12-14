/* AI-authored GC record test (docs/internals/records-design.md sections 4-7
 * and 14, records step 4). Built against the full amalgamation:
 *   make test-record-gc
 * 1. Registry: structural interning (same key, same descriptor; module,
 *    field or kind changes give new ids), layout, cached slab class,
 *    refmap and ref_offsets, and untrusted-key validation.
 * 2. Construction: the value is a record abstract (header, memtype, id),
 *    numeric validation raises before allocating, and get/put round-trip.
 * 3. Barrier: storing a young value into an OLD record logs it (dirtied its
 *    page before generational collection)
 *    (a build with -DBENDER_TEST_RECORD_NO_BARRIER must fail here), and the
 *    value survives later minors and majors.
 * 4. Records over 512 B (malloc-large path, ref_offsets marking) keep every
 *    :value field alive across collections.
 * 5. A long chain of records exceeds the mark depth budget and survives. */
#include RECORD_GC_AMALGAMATION
#include <assert.h>

static int checks;

static const BenderRecordType *intern(const char *module, const char *name, int32_t n,
                                      const char *const *fields, const uint8_t *kinds) {
    size_t lens[128];
    assert(n <= 128);
    const char *err = NULL;
    for (int32_t i = 0; i < n; i++) lens[i] = strlen(fields[i]);
    const BenderRecordType *d = bender_record_intern(module, strlen(module), name, strlen(name),
                                                     n, fields, lens, kinds, &err);
    if (!d) fprintf(stderr, "intern %s failed: %s\n", name, err ? err : "?");
    return d;
}

static const char *intern_error(const char *name, int32_t n, const char *const *fields,
                                const uint8_t *kinds) {
    size_t lens[8];
    const char *err = NULL;
    for (int32_t i = 0; i < n; i++) lens[i] = strlen(fields[i]);
    assert(!bender_record_intern("m", 1, name, strlen(name), n, fields, lens, kinds, &err));
    assert(err);
    return err;
}

static void test_registry(void) {
    static const char *const lr[] = {"l", "r"};
    static const uint8_t vv[] = {BENDER_RECORD_KIND_VALUE, BENDER_RECORD_KIND_VALUE};
    static const uint8_t vf[] = {BENDER_RECORD_KIND_VALUE, TV_F64};
    const BenderRecordType *a = intern("test", "Node", 2, lr, vv);
    const BenderRecordType *b = intern("test", "Node", 2, lr, vv);
    const BenderRecordType *c = intern("other", "Node", 2, lr, vv);
    const BenderRecordType *e = intern("test", "Node", 2, lr, vf);
    assert(a && a == b && c && e);
    assert(a->id != c->id && a->id != e->id && c->id != e->id);
    assert(bender_record_type_by_id(a->id) == a);
    assert(!strcmp(a->atype.name, "Node"));
    assert(a->nfields == 2 && a->nrefs == 2);
    assert(a->size == 2 * sizeof(Bender));
    assert(a->obj_size == sizeof(BenderGCObject) + a->size);
    assert(a->slab_class == bender_slab_class_for(a->obj_size));
#if BENDER_ABSTRACT_GUARD_WIDE && !defined(BENDER_NO_NANBOX)
    assert(a->obj_size == 32 && bender_slab_classes[a->slab_class] == 32);
#endif
    assert(a->refmap == (sizeof(Bender) == 8 ? 0x3u : 0x5u));
    /* Mixed kinds: offsets follow the C align-up walk. */
    static const char *const mixed[] = {"a", "b", "c", "d"};
    static const uint8_t mk[] = {TV_U8, BENDER_RECORD_KIND_VALUE, TV_U16, TV_F64};
    const BenderRecordType *m = intern("test", "Mixed", 4, mixed, mk);
    assert(m->offsets[0] == 0 && m->offsets[1] == 8);
    assert(m->offsets[2] == 8 + sizeof(Bender));
    assert(m->offsets[3] % 8 == 0 && m->align == 8 && m->size % 8 == 0);
    assert(m->nrefs == 1 && m->refmap == 0x2u);
    /* Untrusted keys. */
    static const char *const dup[] = {"x", "x"};
    static const char *const bad[] = {"x y"};
    static const uint8_t bk[] = {BENDER_RECORD_NKINDS};
    assert(strstr(intern_error("D", 2, dup, vv), "duplicate"));
    assert(strstr(intern_error("D", 1, bad, vv), "field name"));
    assert(strstr(intern_error("D", 1, lr, bk), "kind"));
    assert(strstr(intern_error("", 1, lr, vv), "type name"));
    checks += 4;
}

static Bender kw(const char *s) { return bender_ckeywordv(s); }

/* Live record blocks on the host's heap list (no fiber runs here). */
static size_t count_records(void) {
    size_t n = 0;
    for (BenderGCObject *m = bender_vm.blocks; m; m = m->data.next)
        if (bender_gc_type(m) == BENDER_MEMORY_RECORD) n++;
    return n;
}

static void test_construct(void) {
    static const char *const f[] = {"v", "n", "x"};
    static const uint8_t k[] = {BENDER_RECORD_KIND_VALUE, TV_S32, TV_F32};
    const BenderRecordType *d = intern("test", "Rec", 3, f, k);
    Bender args[3] = {bender_wrap_nil(), bender_wrap_number(-7), bender_wrap_number(1e300)};
    Bender r = bender_record_new(d, 3, args);
    void *p = bender_unwrap_abstract(r);
    assert(bender_record_check(r));
    assert(bender_abstract_is_record(p));
    assert(bender_abstract_type(p) == &d->atype);
    assert(bender_abstract_size(p) == d->size);
    BenderGCObject *h = bender_abstract_gcobject(p);
    assert((char *) h == (char *) p - sizeof(BenderGCObject));
    assert(bender_gc_type(h) == BENDER_MEMORY_RECORD);
    assert(bender_record_id(p) == d->id);
    assert(bender_keyeq(bender_core_type(1, &r), "Rec"));
    assert(bender_unwrap_number(bender_get(r, kw("n"))) == -7);
    assert(isinf(bender_unwrap_number(bender_get(r, kw("x"))))); /* f32 overflow rounds */
    assert(bender_checktype(bender_get(r, kw("nope")), BENDER_NIL));
    bender_put(r, kw("v"), bender_cstringv("hello"));
    assert(bender_checktype(bender_get(r, kw("v")), BENDER_STRING));
    /* A conversion error raises before anything is allocated. */
    Bender bad[3] = {bender_wrap_nil(), bender_wrap_number(0.5), bender_wrap_number(0)};
    size_t records = count_records();
    BenderTryState ts;
    if (!bender_try(&ts)) {
        bender_record_new(d, 3, bad);
        assert(0 && "fractional s32 must raise");
    }
    bender_restore(&ts);
    assert(count_records() == records); /* (the panic message is a block) */
    checks++;
}

/* Make the object p old; returns 1 on success. AI-authored (G1 Step 5.5):
 * under generational collection a major tenures it (pages no longer age);
 * otherwise collect until its page is old. */
static int make_old(void *p) {
#if BENDER_GC_GENERATIONAL
    bender_collect();
    return 0 != (((BenderGCObject *) p)->flags & BENDER_MEM_OLD);
#else
    for (int i = 0; i < 8 && !bender_slab_obj_old(p); i++) bender_collect_minor(); /* pages age at minors */
    return bender_slab_obj_old(p);
#endif
}

/* Arm and check the barrier's record of a store into the old object h: the
 * remembered log (generational) or the page's dirty bit. */
static void barrier_arm(void *h) {
#if BENDER_GC_GENERATIONAL
    assert(!(((BenderGCObject *) h)->flags & BENDER_MEM_REMEMBERED));
#else
    bender_slab_page_for(h)->dirty = 0;
#endif
}

static int barrier_recorded(void *h) {
#if BENDER_GC_GENERATIONAL
    return 0 != (((BenderGCObject *) h)->flags & BENDER_MEM_REMEMBERED);
#else
    return bender_slab_page_for(h)->dirty;
#endif
}

static void test_barrier(void) {
    static const char *const lr[] = {"l", "r"};
    static const uint8_t vv[] = {BENDER_RECORD_KIND_VALUE, BENDER_RECORD_KIND_VALUE};
    const BenderRecordType *d = intern("test", "Pair", 2, lr, vv);
    Bender args[2] = {bender_wrap_nil(), bender_wrap_nil()};
    Bender r = bender_record_new(d, 2, args);
    bender_gcroot(r);
    void *h = bender_abstract_gcobject(bender_unwrap_abstract(r));
    assert(make_old(h));
    barrier_arm(h);
    BenderArray *young = bender_array(4);
    bender_array_push(young, bender_wrap_number(42));
    bender_put(r, kw("l"), bender_wrap_array(young));
    /* The barrier recorded the store into the old record. */
    if (!barrier_recorded(h)) {
        fprintf(stderr, "test-record-gc: old record not recorded by a :value store\n");
        exit(1);
    }
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 2000; j++) (void) bender_array(2);
        bender_collect_minor();
    }
    bender_collect();
    Bender got = bender_get(r, kw("l"));
    assert(bender_checktype(got, BENDER_ARRAY));
    assert(bender_unwrap_array(got)->count == 1);
    assert(bender_unwrap_number(bender_unwrap_array(got)->data[0]) == 42);
    bender_gcunroot(r);
    checks++;
}

/* AI-authored (records step 9): the :value store helper that native static
 * site tables call (record_native.c) runs the same barrier; the mutant must
 * fail here too. */
static void test_native_store_barrier(void) {
    static const char *const lr[] = {"l", "r"};
    static const uint8_t vv[] = {BENDER_RECORD_KIND_VALUE, BENDER_RECORD_KIND_VALUE};
    const BenderRecordType *d = intern("test", "NPair", 2, lr, vv);
    Bender args[2] = {bender_wrap_nil(), bender_wrap_nil()};
    Bender r = bender_record_new(d, 2, args);
    bender_gcroot(r);
    void *p = bender_unwrap_abstract(r);
    void *h = bender_abstract_gcobject(p);
    assert(make_old(h));
    barrier_arm(h);
    BenderArray *young = bender_array(4);
    bender_array_push(young, bender_wrap_number(43));
    assert(bender_record_native_store_ref(p, d->offsets[1], bender_wrap_array(young)));
    if (!barrier_recorded(h)) {
        fprintf(stderr, "test-record-gc: old record not recorded by a native :value store\n");
        exit(1);
    }
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 2000; j++) (void) bender_array(2);
        bender_collect_minor();
    }
    bender_collect();
    Bender got = bender_get(r, kw("r"));
    assert(bender_checktype(got, BENDER_ARRAY));
    assert(bender_unwrap_number(bender_unwrap_array(got)->data[0]) == 43);
    bender_gcunroot(r);
    checks++;
}

static void test_large(void) {
    enum { N = 80 };
    static char names[N][8];
    const char *fields[N];
    uint8_t kinds[N];
    for (int i = 0; i < N; i++) {
        snprintf(names[i], sizeof names[i], "f%d", i);
        fields[i] = names[i];
        kinds[i] = (i % 5 == 4) ? TV_F64 : BENDER_RECORD_KIND_VALUE;
    }
    const BenderRecordType *d = intern("test", "Big", N, fields, kinds);
    assert(d->size > BENDER_RECORD_REFMAP_BYTES && d->slab_class == -1);
    assert(d->nrefs == N - N / 5);
    Bender args[N];
    for (int i = 0; i < N; i++)
        args[i] = kinds[i] == TV_F64 ? bender_wrap_number(i) : bender_wrap_nil();
    Bender r = bender_record_new(d, N, args);
    bender_gcroot(r);
    assert(bender_slab_page_for(bender_abstract_gcobject(bender_unwrap_abstract(r))) == NULL);
    for (int i = 0; i < N; i++) {
        if (kinds[i] != BENDER_RECORD_KIND_VALUE) continue;
        BenderArray *a = bender_array(1);
        bender_array_push(a, bender_wrap_number(i));
        bender_put(r, kw(names[i]), bender_wrap_array(a));
    }
    for (int round = 0; round < 3; round++) {
        for (int j = 0; j < 5000; j++) (void) bender_array(2);
        bender_collect_minor();
        bender_collect();
    }
    for (int i = 0; i < N; i++) {
        Bender v = bender_get(r, kw(names[i]));
        if (kinds[i] == TV_F64) {
            assert(bender_unwrap_number(v) == i);
        } else {
            assert(bender_checktype(v, BENDER_ARRAY));
            assert(bender_unwrap_number(bender_unwrap_array(v)->data[0]) == i);
        }
    }
    bender_gcunroot(r);
    checks++;
}

static void test_chain(void) {
    static const char *const f[] = {"next", "i"};
    static const uint8_t k[] = {BENDER_RECORD_KIND_VALUE, TV_S32};
    const BenderRecordType *d = intern("test", "Link", 2, f, k);
    Bender head = bender_wrap_nil();
    bender_gcroot(head);
    for (int i = 0; i < 100000; i++) {
        Bender args[2] = {head, bender_wrap_number(i)};
        Bender n = bender_record_new(d, 2, args);
        bender_gcroot(n);
        bender_gcunroot(head);
        head = n;
    }
    bender_collect();
    bender_collect_minor();
    int count = 0;
    for (Bender x = head; !bender_checktype(x, BENDER_NIL); x = bender_get(x, kw("next"))) {
        assert(bender_unwrap_number(bender_get(x, kw("i"))) == 99999 - count);
        count++;
    }
    assert(count == 100000);
    bender_gcunroot(head);
    checks++;
}

int main(void) {
    assert(!bender_init());
    test_registry();
    test_construct();
    test_barrier();
    test_native_store_barrier();
    test_large();
    test_chain();
    bender_collect();
    printf("record gc: %d checks, arena=%s\n", checks,
           getenv("BENDER_GC_ARENA") ? getenv("BENDER_GC_ARENA") : "default");
    bender_deinit();
    return 0;
}
