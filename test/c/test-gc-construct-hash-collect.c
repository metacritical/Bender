/* AI-authored regression: objects under construction must stay reachable
 * while user-defined abstract hash and compare functions run.
 *
 * An abstract type's hash and compare call bender_collect() and then churn
 * the allocator with sentinel-filled tuples, so a block swept during the
 * callback is handed out again and visibly overwritten even when the slab
 * does not poison freed slots (BENDER_GC_ARENA=0). Under AddressSanitizer
 * with BENDER_GC_ARENA=1 the sweep poisons freed slots, so the same bug
 * reports a use-after-poison instead. A finalizer records every instance
 * that is collected.
 *
 * Construction paths covered:
 *   tuple-begin   bender_tuple_begin + bender_tuple_end (tuple.c)
 *   tuple-n       bender_tuple_n (the fiber argument-tuple path)
 *   struct        bender_struct_begin/put/end, colliding hashes (compare)
 *   struct-dup    duplicate keys, forcing struct_end's rebuild
 *   table         bender_table_put forcing bender_table_rehash
 *   nested        tuple whose element hashes call bender_hash on another
 *                 instance, so hash callbacks nest
 * Table probe modes also check replay order during reentry, nested equality
 * through tuple/struct keys, and callback-free bucket selection across
 * tombstones and rehashes.
 * Each construction result is checked for length, element identity, instance payload,
 * stored hash, lookups, and survival of a later ordinary collection.
 * Usage: test-gc-construct-hash-collect [mode]   (default: all modes)
 * CONSTRUCT_NO_CHURN=1 skips the in-callback churn, leaving detection of a
 * swept block to AddressSanitizer alone (diagnostic runs only). */
#include <bender.h>
#include "state.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Internal util.c helpers (util.h); linked from the static library. */
int32_t bender_array_calchash(const Bender *array, int32_t len);
int32_t bender_kv_calchash(const BenderKV *kvs, int32_t len);

#define MAGIC 0x6bc0ffeeu
#define DEAD 0xdeadbeefu
#define MAX_SLOTS 256
#define N 8

typedef struct {
    uint32_t magic;
    int32_t slot; /* unique per instance, indexes freed[] */
    int32_t id;   /* equality identity used by compare */
    int32_t key;  /* hash value; small so hashes collide */
} Inst;

static int freed[MAX_SLOTS];
static int next_slot;
static int collect_on;
static int callbacks;
static int corrupt_seen;
static int no_churn;
static int max_depth;
static Bender nested_child; /* hashed from inside another hash in nested mode */
static BenderArray *holder; /* rooted: stands in for a fiber stack */
static char probe_events[5]; /* HCHC plus terminator */
static const char *probe_mode;
static size_t probe_event_count;
static BenderTable *probe_reentry;

static void fail(const char *mode, const char *what, int i) {
    fprintf(stderr, "FAIL [%s]: %s (index %d)\n", mode, what, i);
    exit(1);
}

static void probe_event(char event) {
    if (!probe_mode) return;
    if (probe_event_count == sizeof(probe_events) - 1)
        fail(probe_mode, "too many probe callbacks", (int) probe_event_count);
    probe_events[probe_event_count++] = event;
    probe_events[probe_event_count] = '\0';
}

/* Reuse freed slots across many size classes and overwrite them. */
static void churn(void) {
    for (int len = 0; len <= 40; len++) {
        for (int k = 0; k < 4; k++) {
            Bender *t = bender_tuple_begin(len);
            for (int i = 0; i < len; i++) t[i] = bender_wrap_number(-12345.0);
        }
    }
}

static void request(void) {
    callbacks++;
    if (bender_vm.gc_suspend > max_depth) max_depth = bender_vm.gc_suspend;
    if (!collect_on) return;
    bender_collect();
    if (!no_churn) churn();
}

static int32_t inst_hash(void *p, size_t len) {
    Inst *x = (Inst *) p;
    if (len != sizeof(Inst) || x->magic != MAGIC) corrupt_seen++;
    int32_t key = x->key;
    probe_event('H');
    if (probe_reentry && probe_event_count == 3) {
        /* Occupy the first miss's bucket before the second probe reads it. */
        bender_table_put(probe_reentry, bender_wrap_integer(0), bender_wrap_integer(99));
    }
    if (!bender_checktype(nested_child, BENDER_NIL) && x->id < 100)
        (void) bender_hash(nested_child); /* nested callback; key unchanged */
    request();
    return key;
}

static int inst_compare(void *a, void *b) {
    Inst *x = (Inst *) a, *y = (Inst *) b;
    if (x->magic != MAGIC || y->magic != MAGIC) corrupt_seen++;
    int32_t xi = x->id, yi = y->id;
    probe_event('C');
    request();
    return xi < yi ? -1 : (xi > yi ? 1 : 0);
}

static int inst_gc(void *p, size_t len) {
    (void) len;
    Inst *x = (Inst *) p;
    if (x->magic == MAGIC && x->slot >= 0 && x->slot < MAX_SLOTS) freed[x->slot] = 1;
    x->magic = DEAD;
    return 0;
}

static const BenderAbstractType inst_type = {
    .name = "test/construct-hash-collect",
    .gc = inst_gc,
    .compare = inst_compare,
    .hash = inst_hash,
};

static Bender inst(int32_t id) {
    Inst *x = (Inst *) bender_abstract(&inst_type, sizeof(Inst));
    x->magic = MAGIC;
    x->slot = next_slot++;
    x->id = id;
    x->key = id % 3;
    Bender v = bender_wrap_abstract(x);
    bender_array_push(holder, v);
    return v;
}

static void check_inst(const char *mode, Bender v, int i) {
    if (!bender_checktype(v, BENDER_ABSTRACT)) fail(mode, "element is not an abstract", i);
    Inst *x = (Inst *) bender_unwrap_abstract(v);
    if (bender_abstract_type(x) != &inst_type) fail(mode, "abstract type clobbered", i);
    if (x->magic != MAGIC) fail(mode, "instance payload clobbered", i);
    if (freed[x->slot]) fail(mode, "reachable instance was finalized", i);
}

static void reset(void) {
    holder->count = 0;
    bender_collect();
    next_slot = 0;
    memset(freed, 0, sizeof(freed));
    callbacks = 0;
    corrupt_seen = 0;
}

/* Collections now run normally and must not touch the result. */
static void after(const char *mode, Bender result) {
    if (corrupt_seen) fail(mode, "callback saw a clobbered instance", corrupt_seen);
    if (callbacks == 0) fail(mode, "no hash/compare callback ran", 0);
    if (bender_vm.gc_suspend != 0) fail(mode, "gc_suspend not restored", bender_vm.gc_suspend);
    bender_gcroot(result);
    holder->count = 0;
    uint64_t cycle = bender_vm.gc_visit_cycle;
    bender_collect();
    if (bender_vm.gc_visit_cycle == cycle) fail(mode, "collection after construction did not run", 0);
    churn();
}

static void check_tuple(const char *mode, const Bender *tup, const Bender *want) {
    if (bender_tuple_length(tup) != N) fail(mode, "tuple length clobbered", bender_tuple_length(tup));
    for (int i = 0; i < N; i++) {
        if (!bender_equals(tup[i], want[i]) || bender_unwrap_abstract(tup[i]) != bender_unwrap_abstract(want[i]))
            fail(mode, "tuple element clobbered", i);
        check_inst(mode, tup[i], i);
    }
    if (bender_tuple_hash(tup) != bender_array_calchash(tup, N)) fail(mode, "tuple hash mismatch", 0);
}

static void test_tuple(const char *mode, int use_n, int nested) {
    reset();
    Bender want[N];
    for (int i = 0; i < N; i++) want[i] = inst(i);
    if (nested) nested_child = inst(100);
    collect_on = 1;
    const Bender *tup;
    if (use_n) {
        tup = bender_tuple_n(holder->data, N);
    } else {
        Bender *t = bender_tuple_begin(N);
        for (int i = 0; i < N; i++) t[i] = holder->data[i];
        tup = bender_tuple_end(t);
    }
    collect_on = 0;
    check_tuple(mode, tup, want);
    if (nested) {
        check_inst(mode, nested_child, -1);
        if (callbacks < 2 * N) fail(mode, "hash callbacks did not nest", callbacks);
        nested_child = bender_wrap_nil();
    }
    after(mode, bender_wrap_tuple(tup));
    check_tuple(mode, tup, want);
    bender_gcunroot(bender_wrap_tuple(tup));
}

static void check_struct(const char *mode, BenderStruct s, const Bender *keys,
                         const Bender *vals, int n) {
    if (bender_struct_length(s) != n) fail(mode, "struct length clobbered", bender_struct_length(s));
    for (int i = 0; i < n; i++) {
        check_inst(mode, keys[i], i);
        check_inst(mode, vals[i], i);
        Bender got = bender_struct_get(s, keys[i]);
        if (!bender_checktype(got, BENDER_ABSTRACT) ||
                bender_unwrap_abstract(got) != bender_unwrap_abstract(vals[i]))
            fail(mode, "struct lookup clobbered", i);
    }
    if (bender_struct_hash(s) != bender_kv_calchash(s, bender_struct_capacity(s)))
        fail(mode, "struct hash mismatch", 0);
}

static void test_struct(const char *mode, int dup) {
    reset();
    Bender keys[N], vals[N];
    for (int i = 0; i < N; i++) {
        keys[i] = inst(i);
        vals[i] = inst(100 + i);
    }
    Bender dupkey = bender_wrap_nil(), dupval = bender_wrap_nil();
    if (dup) {
        dupkey = inst(3);   /* equal to keys[3] by compare, distinct object */
        dupval = inst(200);
    }
    collect_on = 1;
    BenderKV *st = bender_struct_begin(N + (dup ? 1 : 0));
    for (int i = 0; i < N; i++) bender_struct_put(st, keys[i], vals[i]);
    if (dup) bender_struct_put(st, dupkey, dupval);
    BenderStruct s = bender_struct_end(st);
    collect_on = 0;
    if (dup) vals[3] = dupval; /* replace keeps keys[3] and the new value */
    check_struct(mode, s, keys, vals, N);
    after(mode, bender_wrap_struct(s));
    check_struct(mode, s, keys, vals, N);
    bender_gcunroot(bender_wrap_struct(s));
}

static void test_table(const char *mode) {
    reset();
    BenderTable *t = bender_table(4);
    bender_gcroot(bender_wrap_table(t));
    Bender keys[2 * N];
    /* Phase A: keys reachable only through the table afterwards. */
    for (int i = 0; i < N; i++) {
        keys[i] = inst(i);
        bender_table_put(t, keys[i], bender_wrap_integer(i));
    }
    holder->count = 0;
    /* Phase B: every insertion hashes, and growth rehashes the old keys. */
    collect_on = 1;
    int32_t cap0 = t->capacity;
    for (int i = N; i < 2 * N; i++) {
        keys[i] = inst(i);
        bender_table_put(t, keys[i], bender_wrap_integer(i));
    }
    collect_on = 0;
    if (t->capacity == cap0) fail(mode, "table did not rehash", cap0);
    for (int i = 0; i < 2 * N; i++) {
        check_inst(mode, keys[i], i);
        Bender got = bender_table_get(t, keys[i]);
        if (!bender_checktype(got, BENDER_NUMBER) || bender_unwrap_integer(got) != i)
            fail(mode, "table lookup clobbered", i);
    }
    if (t->count != 2 * N) fail(mode, "table count clobbered", t->count);
    after(mode, bender_wrap_table(t));
    for (int i = 0; i < 2 * N; i++) check_inst(mode, keys[i], i);
    bender_gcunroot(bender_wrap_table(t));
    bender_gcunroot(bender_wrap_table(t));
}

/* AI-authored probe replay regression. Tuple/struct hashes are cached, but
 * comparing colliding keys can still descend through containers to an abstract. */
static Bender probe_key(int32_t id, BenderType type) {
    Bender key = inst(id);
    if (type == BENDER_ABSTRACT) return key;
    key = bender_wrap_tuple(bender_tuple_n(&key, 1));
    if (type == BENDER_TUPLE) {
        key = bender_wrap_tuple(bender_tuple_n(&key, 1));
    } else {
        BenderKV *st = bender_struct_begin(1);
        bender_struct_put(st, bender_wrap_true(), key);
        key = bender_wrap_struct(bender_struct_end(st));
    }
    bender_array_push(holder, key);
    return key;
}

static void test_table_probe_replay(const char *mode, BenderType type) {
    reset();
    BenderTable *t = bender_table(8);
    Bender vt = bender_wrap_table(t);
    bender_gcroot(vt);
    Bender first = probe_key(3, type), second = probe_key(6, type);
    Bender one = bender_wrap_integer(1), two = bender_wrap_integer(2);
    if (bender_hash(first) != bender_hash(second)) fail(mode, "keys do not collide", 0);
    bender_table_put(t, first, one);
    int32_t cap = t->capacity;
    probe_event_count = 0;
    probe_events[0] = '\0';
    probe_mode = mode;
    probe_reentry = type == BENDER_ABSTRACT ? t : NULL;
    collect_on = 1;
    bender_table_put(t, second, two);
    collect_on = 0;
    probe_mode = NULL;
    probe_reentry = NULL;
    const char *expect = type == BENDER_ABSTRACT ? "HCHC" : "CC";
    if (probe_event_count != strlen(expect) || strcmp(probe_events, expect)) {
        fprintf(stderr, "expected callback order %s, got %s\n", expect, probe_events);
        fail(mode, "callback replay changed", (int) probe_event_count);
    }
    if (t->capacity != cap) fail(mode, "insertion unexpectedly rehashed", cap);
    if (t->count != (type == BENDER_ABSTRACT ? 3 : 2)) fail(mode, "wrong table count", t->count);
    if (type == BENDER_ABSTRACT &&
            !bender_equals(bender_table_rawget(t, bender_wrap_integer(0)), bender_wrap_integer(99)))
        fail(mode, "reentrant insertion was lost", 0);
    after(mode, vt);
    if (!bender_equals(bender_table_rawget(t, first), one) ||
            !bender_equals(bender_table_rawget(t, second), two))
        fail(mode, "colliding key missing after collection", 0);
    bender_gcunroot(vt);
    bender_gcunroot(vt);
}

/* AI-authored callback-free insertion regression: keep the initial key on a
 * signed-zero hit, prefer true empty slots, and re-probe even on a rehash
 * that keeps capacity unchanged. Two mutable arrays remain distinct keys. */
static void test_table_probe_pure(const char *mode) {
    reset();
    BenderTable *t = bender_table(4);
    Bender vt = bender_wrap_table(t);
    bender_gcroot(vt);
    int32_t cap = t->capacity;
    Bender zero = bender_wrap_number(0.0), negzero = bender_wrap_number(-0.0);
    Bender flag = bender_wrap_false(), one = bender_wrap_integer(1), two = bender_wrap_integer(2);
    bender_table_put(t, flag, one); /* false and both zeros hash to zero */
    bender_table_put(t, negzero, one);
    bender_table_put(t, zero, two);
    BenderKV *stored = bender_table_find(t, zero);
    if (t->count != 2 || !bender_checktype(stored->key, BENDER_NUMBER) ||
            !signbit(bender_unwrap_number(stored->key)) || !bender_equals(stored->value, two))
        fail(mode, "signed-zero replacement did not preserve the original key", 0);
    BenderKV *tombstone = bender_table_find(t, flag);
    bender_table_remove(t, flag);
    bender_table_put(t, flag, one);
    if (t->capacity != cap || t->count != 2 || t->deleted != 1 ||
            !bender_checktype(tombstone->key, BENDER_NIL) ||
            !bender_equals(tombstone->value, flag) || bender_table_find(t, flag) == tombstone)
        fail(mode, "insertion did not prefer the true empty bucket", t->deleted);

    BenderArray *a = bender_array(1), *b = bender_array(1);
    Bender ka = bender_wrap_array(a), kb = bender_wrap_array(b);
    bender_table_put(t, ka, one);
    bender_table_remove(t, flag);
    if (t->count != 2 || t->deleted != 2) fail(mode, "bad setup for same-capacity rehash", t->deleted);
    bender_table_put(t, kb, two);
    if (t->capacity != cap || t->count != 3 || t->deleted != 0)
        fail(mode, "expected a same-capacity rehash", t->capacity);
    bender_array_push(a, one);
    bender_array_push(b, one);
    for (int i = 10; i < 26; i++) bender_table_put(t, bender_wrap_integer(i), one);
    if (t->capacity <= cap || t->count != 19 || t->deleted != 0)
        fail(mode, "expected growth with intact counts", t->capacity);
    bender_collect();
    if (!bender_equals(bender_table_rawget(t, ka), one) ||
            !bender_equals(bender_table_rawget(t, kb), two))
        fail(mode, "mutable identity keys did not survive rehash", 0);
    stored = bender_table_find(t, zero);
    if (!bender_checktype(stored->key, BENDER_NUMBER) || !signbit(bender_unwrap_number(stored->key)) ||
            !bender_equals(stored->value, two))
        fail(mode, "signed-zero key did not survive rehash", 0);
    for (int i = 10; i < 26; i++)
        if (!bender_equals(bender_table_rawget(t, bender_wrap_integer(i)), one))
            fail(mode, "insertion lost across growth", i);
    bender_gcunroot(vt);
}

int main(int argc, char **argv) {
    if (bender_init()) {
        fprintf(stderr, "bender_init failed\n");
        return 1;
    }
    const char *mode = argc > 1 ? argv[1] : "all";
    no_churn = NULL != getenv("CONSTRUCT_NO_CHURN");
    int all = !strcmp(mode, "all");
    nested_child = bender_wrap_nil();
    holder = bender_array(4 * N);
    bender_gcroot(bender_wrap_array(holder));
    int ran = 0;
    if (all || !strcmp(mode, "tuple-begin")) { test_tuple("tuple-begin", 0, 0); ran++; }
    if (all || !strcmp(mode, "tuple-n")) { test_tuple("tuple-n", 1, 0); ran++; }
    if (all || !strcmp(mode, "struct")) { test_struct("struct", 0); ran++; }
    if (all || !strcmp(mode, "struct-dup")) { test_struct("struct-dup", 1); ran++; }
    if (all || !strcmp(mode, "table")) { test_table("table"); ran++; }
    if (all || !strcmp(mode, "nested")) { test_tuple("nested", 0, 1); ran++; }
    if (all || !strcmp(mode, "probe-abstract")) { test_table_probe_replay("probe-abstract", BENDER_ABSTRACT); ran++; }
    if (all || !strcmp(mode, "probe-tuple")) { test_table_probe_replay("probe-tuple", BENDER_TUPLE); ran++; }
    if (all || !strcmp(mode, "probe-struct")) { test_table_probe_replay("probe-struct", BENDER_STRUCT); ran++; }
    if (all || !strcmp(mode, "probe-pure")) { test_table_probe_pure("probe-pure"); ran++; }
    if (!ran) {
        fprintf(stderr, "unknown mode %s\n", mode);
        return 2;
    }
    bender_gcunroot(bender_wrap_array(holder));
    bender_deinit();
    printf("PASS: %s: constructions intact across hash/compare collection requests"
           " (max callback gc_suspend depth %d)\n", mode, max_depth);
    return 0;
}
