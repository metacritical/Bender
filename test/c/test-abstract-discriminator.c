/* AI-authored discriminator safety test (docs/internals/records-design.md
 * sections 4 and 14, records step 3). Built against the full amalgamation:
 *   make test-abstract-discriminator
 * 1. Static layout contract: record_guard sits sizeof(BenderGCObject) before
 *    data, the 64-bit head stays 64 bytes, BENDER_MEMORY_RECORD is reserved
 *    before the weak table types, and the config bit is set.
 * 2. Every abstract allocation path writes record_guard = 0, including into
 *    a deliberately dirtied slab slot and with BENDER_ABSTRACT_CTL_INIT=0.
 * 3. A forged record (bare GC header with the RECORD memory type) placed
 *    right after memory full of &bender_tvec_type / &bender_s64_type words:
 *    the old head read would have returned the forged type pointer; every
 *    record-aware accessor and abstract type check must reject it. */
#include DISCRIMINATOR_AMALGAMATION
#include <assert.h>

_Static_assert(offsetof(BenderAbstractHead, data) - offsetof(BenderAbstractHead, record_guard)
               == sizeof(BenderGCObject), "guard sits where a record keeps gc.flags");
_Static_assert(sizeof(((BenderAbstractHead *) 0)->record_guard) == 4, "guard is an int32");
#if BENDER_ABSTRACT_GUARD_WIDE
_Static_assert(sizeof(BenderGCObject) == 16, "LP64/LLP64 GC header");
_Static_assert(offsetof(BenderAbstractHead, record_guard) == 48, "guard reuses the tail pad");
_Static_assert(sizeof(BenderAbstractHead) == 64, "head size unchanged on 64-bit");
_Static_assert(offsetof(BenderAbstractHead, data) == 64, "payload offset unchanged");
#else
_Static_assert(sizeof(BenderGCObject) == 8, "ILP32 GC header");
#endif
_Static_assert(BENDER_MEMORY_RECORD == BENDER_RECORD_MEMTYPE, "public memtype value");
_Static_assert(BENDER_MEMORY_RECORD == BENDER_MEMORY_THREADED_ABSTRACT + 1, "inserted after threaded");
_Static_assert(BENDER_MEMORY_RECORD < BENDER_MEMORY_TABLE_WEAKK, "not weak");
_Static_assert(BENDER_MEMORY_ARRAY_WEAK <= BENDER_MEM_TYPEBITS, "memtypes fit the type byte");
_Static_assert(BENDER_CURRENT_CONFIG_BITS & BENDER_ABSTRACT_RECORD_GUARD_BIT, "ABI bit");

static const BenderAbstractType probe_type = {.name = "test/discriminator"};
static int checks;

static void check_plain(void *p, const BenderAbstractType *at, size_t size) {
    BenderAbstractHead *h = bender_abstract_head(p);
    assert(h->record_guard == 0);
    assert(bender_abstract_guard_word(p) == 0);
    assert(!bender_abstract_is_record(p));
    assert(bender_abstract_type(p) == at);
    assert(bender_abstract_size(p) == size);
    assert(bender_abstract_gcobject(p) == &h->gc);
    checks++;
}

/* Dirty the next unused bump slot of the page holding `first`, then allocate
 * there; returns 1 if the allocation landed in the dirtied slot. */
static int dirty_slot_birth(size_t payload) {
    size_t size = sizeof(BenderAbstractHead) + payload;
    int cls = bender_slab_class_for(size);
    void *first = bender_abstract(&probe_type, payload);
    check_plain(first, &probe_type, payload);
    BenderSlabPage *page = bender_slab_page_for(bender_abstract_head(first));
    /* page_for validates both arena and directory-backed pages. ILP32
     * has only the latter. AI-authored by OpenAI GPT-6.3 Astra. */
    if (!page || cls < 0 || page->class_index != cls ||
            (size_t) page->bump + bender_slab_classes[cls] > BENDER_SLAB_USABLE) return 0;
    BenderAbstractHead *next = (void *)((char *) BENDER_SLAB_SLOTS(page) + page->bump);
    BENDER_SLAB_UNPOISON(next, bender_slab_classes[cls]);
    memset(next, 0xA5, bender_slab_classes[cls]);
    next->record_guard = BENDER_MEMORY_RECORD | (7 << 16); /* looks like a record */
    void *p = bender_abstract(&probe_type, payload);
    if (bender_abstract_head(p) != next) return 0;
    check_plain(p, &probe_type, payload);
    return 1;
}

static void forged_record(void) {
    /* [ words holding forged type pointers ][ record GC header ][ payload ] */
    union {
        long long align;
        unsigned char bytes[256];
    } mem;
    const BenderAbstractType *forged[2] = {&bender_tvec_type, NULL};
#ifdef BENDER_INT_TYPES
    forged[1] = &bender_s64_type;
#endif
    for (int f = 0; f < 2; f++) {
        if (!forged[f]) continue;
        memset(&mem, 0, sizeof(mem));
        size_t hdr = 128; /* 16-aligned, like a slab slot boundary */
        for (size_t o = 0; o + sizeof(void *) <= hdr; o += sizeof(void *))
            memcpy(mem.bytes + o, &forged[f], sizeof(void *));
        BenderGCObject *gco = (BenderGCObject *)(mem.bytes + hdr);
        gco->flags = BENDER_MEMORY_RECORD | (3 << 16);
        void *p = mem.bytes + hdr + sizeof(BenderGCObject);
        uint64_t field = (uint64_t)(uintptr_t) forged[f];
        memcpy(p, &field, sizeof(field)); /* a user-controlled :u64 field */
        /* The pre-step-3 accessor read the previous slot: the hazard is real. */
        assert(bender_abstract_head(p)->type == forged[f]);
        /* Record-aware accessors classify and reject it. */
        assert(bender_abstract_is_record(p));
        assert(bender_abstract_gcobject(p) == gco);
        assert(bender_abstract_type(p) != forged[f]);
        assert(bender_abstract_type(p) != NULL);
        assert(!strcmp(bender_abstract_type(p)->name, "core/record"));
        assert(bender_abstract_size(p) == 0);
        Bender x = bender_wrap_abstract(p);
        assert(bender_checkabstract(x, &bender_tvec_type) == NULL);
        assert(bender_checkabstract(x, forged[f]) == NULL);
        void *data; int64_t length; int f64, nan;
        assert(!bender_tvec_raw(x, &data, &length, &f64, &nan));
#ifdef BENDER_INT_TYPES
        assert(bender_is_int(x) == BENDER_INT_NONE);
#endif
        Bender t = bender_core_type(1, &x);
        assert(bender_keyeq(t, "core/record"));
        /* Its record type id survives in the upper flag bits. */
        assert(((uint32_t) bender_abstract_guard_word(p) >> 16) == 3);
        checks++;
    }
}

int main(void) {
    assert(!bender_init());
    const char *ctl = getenv("BENDER_ABSTRACT_CTL_INIT");
    const char *arena = getenv("BENDER_GC_ARENA");
    int dirty_hits = 0;
    /* Every slab class and the malloc-large path, begin+end and one-shot. */
    for (size_t payload = 0; payload <= 2048; payload += (payload < 128 ? 8 : 120)) {
        void *a = bender_abstract(&probe_type, payload);
        check_plain(a, &probe_type, payload);
        void *b = bender_abstract_end(bender_abstract_begin(&probe_type, payload));
        check_plain(b, &probe_type, payload);
        dirty_hits += dirty_slot_birth(payload);
    }
    /* Large blocks over recycled dirty heap memory. */
    for (int i = 0; i < 8; i++) {
        size_t payload = 4096 + 512 * (size_t) i;
        void *junk = malloc(sizeof(BenderAbstractHead) + payload);
        assert(junk);
        memset(junk, 0xA5, sizeof(BenderAbstractHead) + payload);
        free(junk);
        check_plain(bender_abstract(&probe_type, payload), &probe_type, payload);
    }
#ifdef BENDER_EV
    for (size_t payload = 0; payload <= 600; payload += 200) {
        void *t = bender_abstract_threaded(&probe_type, payload);
        check_plain(t, &probe_type, payload);
        assert(bender_gc_type(bender_abstract_gcobject(t)) == BENDER_MEMORY_THREADED_ABSTRACT);
    }
#endif
    /* Core abstract kinds keep reading as themselves. */
    Bender tv;
    assert(!bender_dostring(bender_core_env(NULL), "(tvec/new :f64 4)", "disc", &tv));
    assert(bender_checkabstract(tv, &bender_tvec_type));
    check_plain(bender_unwrap_abstract(tv), &bender_tvec_type,
                bender_abstract_head(bender_unwrap_abstract(tv))->size);
    forged_record();
    assert(dirty_hits > 0);
    printf("abstract discriminator: %d checks, %d dirty-slot births, ctl_init=%s arena=%s\n",
           checks, dirty_hits, ctl ? ctl : "default", arena ? arena : "default");
    bender_collect();
    bender_deinit();
    return 0;
}
