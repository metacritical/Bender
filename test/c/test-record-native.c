/* AI-authored test of the native record binding and guards (records step 9,
 * docs/internals/records-step9-design.md section 6, C1). Built against the
 * full amalgamation by `make test-record-native`, once normally and once
 * with -DBENDER_TEST_RECORD_SLOW (every bind refused):
 * - bind is idempotent and record/define of the same key gives the same id;
 * - a layout mismatch gives BENDER_RECORD_GUARD_NONE and a NULL descriptor;
 * - a large type reports its large flag;
 * - the refused word never matches a record or an ordinary abstract;
 * - a record's guard survives promotion and the G1 Step 5 header bits;
 * - the keyed-constructor type check and the :value store helper. */
#include RECORD_NATIVE_AMALGAMATION
#include <assert.h>

static int checks;


static const char *const lr[] = {"l", "r"};
static const uint8_t vv[] = {BENDER_RECORD_KIND_VALUE, BENDER_RECORD_KIND_VALUE};
static const uint32_t vv_off[] = {0, 8};

/* record/define through the core environment, as a unit thunk runs it. */
static Bender define_type(const char *src) {
    BenderTable *env = bender_core_env(NULL);
    Bender out = bender_wrap_nil();
    int status = bender_dostring(env, src, "test-record-native", &out);
    assert(status == 0);
    return out;
}

#ifdef BENDER_TEST_RECORD_SLOW
static void test_slow(void) {
    const void *desc = (const void *) 1;
    int32_t large = 7;
    uint32_t gw = bender_record_native_bind("m", "Pair", 2, lr, vv, vv_off, 16, &desc, &large);
    assert(gw == BENDER_RECORD_GUARD_NONE && desc == NULL && large == 0);
    Bender t = define_type("(record/define \"Pair\" '[l r] \"m\")");
    assert(bender_record_native_type_desc(t) == NULL);
    checks++;
}

#else
static const BenderAbstractType plain_type = {"test/plain", BENDER_ATEND_NAME};
static Bender kw(const char *s) { return bender_ckeywordv(s); }

static void test_bind(void) {
    const void *desc = NULL, *desc2 = NULL;
    int32_t large = -1;
    uint32_t gw = bender_record_native_bind("m", "Pair", 2, lr, vv, vv_off, 16, &desc, &large);
    assert(gw != BENDER_RECORD_GUARD_NONE && desc != NULL && large == 0);
    assert((gw & 0xFFFFu) == BENDER_RECORD_MEMTYPE);
    assert((gw >> 16) == ((const BenderRecordType *) desc)->id);
    /* Idempotent. */
    assert(bender_record_native_bind("m", "Pair", 2, lr, vv, vv_off, 16, &desc2, NULL) == gw);
    assert(desc2 == desc);
    /* The thunk's later record/define interns the same type. */
    Bender t = define_type("(record/define \"Pair\" '[l r] \"m\")");
    assert(bender_record_native_type_desc(t) == desc);
    assert(bender_record_type_unwrap(t) == desc);
    assert(bender_record_native_type_desc(bender_wrap_nil()) == NULL);
    assert(bender_record_native_type_desc(bender_wrap_number(1)) == NULL);
    /* Layout mismatches refuse. */
    static const uint32_t bad_off[] = {0, 16};
    assert(bender_record_native_bind("m", "Pair", 2, lr, vv, bad_off, 16, &desc2, &large)
           == BENDER_RECORD_GUARD_NONE && desc2 == NULL);
    assert(bender_record_native_bind("m", "Pair", 2, lr, vv, vv_off, 24, &desc2, &large)
           == BENDER_RECORD_GUARD_NONE && desc2 == NULL);
    /* Mixed kinds follow the align-up walk. */
    static const char *const mixed[] = {"a", "b", "c", "d"};
    static const uint8_t mk[] = {TV_U8, BENDER_RECORD_KIND_VALUE, TV_U16, TV_F64};
    static const uint32_t mk_off[] = {0, 8, 16, 24};
    assert(bender_record_native_bind("m", "Mixed", 4, mixed, mk, mk_off, 32, &desc2, &large)
           != BENDER_RECORD_GUARD_NONE && desc2 != NULL);
    /* A malformed key (duplicate field) refuses. */
    static const char *const dup[] = {"x", "x"};
    assert(bender_record_native_bind("m", "Dup", 2, dup, vv, vv_off, 16, &desc2, &large)
           == BENDER_RECORD_GUARD_NONE && desc2 == NULL);
    checks++;
}

static void test_large(void) {
    enum { N = 80 };
    static char names[N][8];
    const char *fields[N];
    uint8_t kinds[N];
    uint32_t offs[N];
    for (int i = 0; i < N; i++) {
        snprintf(names[i], sizeof names[i], "f%d", i);
        fields[i] = names[i];
        kinds[i] = BENDER_RECORD_KIND_VALUE;
        offs[i] = (uint32_t) (8 * i);
    }
    const void *desc = NULL;
    int32_t large = 0;
    uint32_t gw = bender_record_native_bind("m", "Big", N, fields, kinds, offs, 8 * N, &desc, &large);
    assert(gw != BENDER_RECORD_GUARD_NONE && desc != NULL && large == 1);
    assert(((const BenderRecordType *) desc)->slab_class < 0);
    checks++;
}

static void test_guard(void) {
    const void *desc = NULL;
    uint32_t gw = bender_record_native_bind("m", "Pair", 2, lr, vv, vv_off, 16, &desc, NULL);
    Bender args[2] = {bender_wrap_nil(), bender_wrap_nil()};
    Bender r = bender_record_new(desc, 2, args);
    bender_gcroot(r);
    void *p = bender_unwrap_abstract(r);
    BenderGCObject *h = bender_abstract_gcobject(p);
    assert(bender_record_guard(p) == gw);
    assert(bender_record_guard(p) != BENDER_RECORD_GUARD_NONE);
    /* Every mutable header bit leaves the guard unchanged. */
    int32_t saved = h->flags;
    static const int32_t bits[] = {BENDER_MEM_YOUNG, BENDER_MEM_DISABLED, BENDER_MEM_ISOLATED,
                                   BENDER_MEM_EPOCH_MASK, BENDER_MEM_OLD, BENDER_MEM_REMEMBERED,
                                   BENDER_MEM_AGED};
    for (size_t i = 0; i < sizeof bits / sizeof bits[0]; i++) {
        h->flags = saved | bits[i];
        assert(bender_record_guard(p) == gw);
        h->flags = saved & ~bits[i];
        assert(bender_record_guard(p) == gw);
    }
    h->flags = saved;
    /* Promotion (real minors). */
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 2000; j++) (void) bender_array(2);
        bender_collect_minor();
    }
    bender_collect();
    assert(bender_record_guard(p) == gw);
    /* An ordinary abstract's guard is 0, and nothing matches the refused word. */
    void *ord = bender_abstract_begin(&plain_type, 16);
    assert(bender_record_guard(ord) == 0);
    assert(bender_record_guard(ord) != BENDER_RECORD_GUARD_NONE);
    /* The :value store helper stores and barriers; untraced values inline. */
    assert(bender_record_native_store_value(p, 0, bender_wrap_number(3)));
    assert(bender_unwrap_number(bender_get(r, kw("l"))) == 3);
    BenderArray *a = bender_array(1);
    assert(bender_record_native_store_value(p, 8, bender_wrap_array(a)));
    assert(bender_checktype(bender_get(r, kw("r")), BENDER_ARRAY));
    /* Loads canonicalise NaN like bender_wrap_number_safe. */
    double nan_bits;
    uint64_t u = UINT64_C(0x7FFC000000000001);
    memcpy(&nan_bits, &u, 8);
    Bender lv = bender_record_native_load_f64(&nan_bits);
    Bender sv = bender_wrap_number_safe(nan_bits);
    assert(!memcmp(&lv, &sv, sizeof(Bender)));
    double one = 1.5;
    lv = bender_record_native_load_f64(&one);
    assert(bender_checktype(lv, BENDER_NUMBER) && bender_unwrap_number(lv) == 1.5);
    bender_gcunroot(r);
    checks++;
}

#endif

int main(void) {
    assert(!bender_init());
#ifdef BENDER_TEST_RECORD_SLOW
    test_slow();
#else
    test_bind();
    test_large();
    test_guard();
#endif
    bender_collect();
    printf("record native: %d checks%s\n", checks,
#ifdef BENDER_TEST_RECORD_SLOW
           " (record-slow build)"
#else
           ""
#endif
    );
    bender_deinit();
    return 0;
}
