/* AI-authored test for the G1/G2 nursery Step 1 young pages
 * (docs/internals/gc-nursery-design.md, section 11). Built against the full
 * amalgamation:
 *   make test-gc-young-pages          (all scenarios, then every mutant)
 *
 * 1. Layout: the 64-byte page header, the class capacity table, and the
 *    `(top - 1) & mask` identity at an empty, mid and full page for every
 *    class (the one-word cursor of Step 2 relies on it).
 * 2. Bookkeeping: bender_vm.block_count equals the listed objects plus the
 *    unlisted young objects counted from page extents; reset, promotion and
 *    reserve counters move; the reserve never exceeds its cap.
 * 3. Survivors keep identity and content across many fiber minors, a global
 *    minor and a major (arrays, tuples, structs, strings, functions, records
 *    are young-eligible).
 * 4. Orphans: an ev task that dies with live young objects hands its chains
 *    over, and the next global minor promotes or resets them.
 * 5. A forced weak-registry overflow leaves young pages untouched until the
 *    major.
 * 6. The page directory's backward-shift removal on a small table with
 *    colliding and wrapping probe runs (test_dir_remove).
 * 7. Step 2: an inline young array birth of generated native code
 *    (bender-native-alloc.h) builds the runtime's object and, once synced,
 *    charges every counter exactly as the runtime constructor does
 *    (cfun_native_births).
 * 8. Step 5.5 baseline: a partly live cursor page stops accepting native
 *    births after a minor; its rooted object survives a refill, another
 *    minor and a major.
 *
 * Run with BENDER_HEAP_VERIFY=1 (the Makefile target does): the heap
 * verifier recounts listed objects plus young extents against block_count,
 * checks every young page and aborts on a stamped object on a reset page.
 * The mutants (-DBENDER_YOUNG_TEST_*) each break one rule and must make this
 * program fail. */
#include YOUNG_PAGES_AMALGAMATION
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "young pages test failed at %d: %s\n", __LINE__, #expr); \
    exit(1); \
} } while (0)

static void test_layout(void) {
#if UINTPTR_MAX > 0xFFFFFFFFu
    REQUIRE(sizeof(BenderSlabPage) == 64);
#endif
    static const int cap[BENDER_SLAB_NCLASSES] = {126, 84, 63, 42, 31, 21, 15, 10, 7};
    for (int cls = 0; cls < BENDER_SLAB_NCLASSES; cls++) {
        size_t slot = bender_slab_classes[cls];
        REQUIRE(BENDER_SLAB_USABLE / slot == (size_t) cap[cls]);
        /* A page-aligned fake page: the identity the Step 2 cursor needs. */
        uintptr_t base = (uintptr_t) 0x40000000u;
        size_t extents[3] = {0, slot * (size_t) (cap[cls] / 2), slot * (size_t) cap[cls]};
        for (int e = 0; e < 3; e++) {
            uintptr_t top = base + BENDER_SLAB_HEADER_BYTES + extents[e];
            uintptr_t off = (top - 1) & (BENDER_SLAB_PAGE_SIZE - 1);
            REQUIRE(off >= BENDER_SLAB_HEADER_BYTES - 1 && off <= BENDER_SLAB_PAGE_SIZE - 1);
            REQUIRE(((top - 1) & BENDER_SLAB_PAGE_MASK) == base);
            REQUIRE(((top - 1) & BENDER_SLAB_PAGE_MASK) == (uintptr_t) (base) ||
                    extents[e] == (size_t) cap[cls] * slot);
        }
    }
    /* No flag of the page header can alias the header bits of an object. */
    REQUIRE((BENDER_MEM_YOUNG & (BENDER_MEM_TYPEBITS | BENDER_MEM_EPOCH_MASK |
                                 BENDER_MEM_DISABLED | BENDER_MEM_ISOLATED)) == 0);
}

/* bender_slab_dir_remove on a small table (16 buckets) whose entries collide
 * and wrap past the last bucket: fake page-aligned bases are picked so seven
 * of them have homes in buckets 13..15 and 0. After every removal, in several
 * orders, each remaining entry must still be found, the removed one must be
 * gone (a second removal returns 0), and the count must match. The VM's own
 * table is swapped out for the test and restored after it. */
#define DIR_TEST_N 7
static void dir_check(BenderSlabState *ss, uintptr_t *keys, int *present) {
    size_t n = 0;
    for (int k = 0; k < DIR_TEST_N; k++) {
        BenderSlabPage *hit = bender_slab_dir_lookup(ss, keys[k]);
        REQUIRE(present[k] ? hit == (BenderSlabPage *) keys[k] : NULL == hit);
        n += (size_t) present[k];
    }
    REQUIRE(ss->dir_count == n);
}

static void test_dir_remove(void) {
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    REQUIRE(NULL != ss);
    BenderSlabPage **saved_dir = ss->dir;
    size_t saved_cap = ss->dir_cap, saved_count = ss->dir_count;
    uintptr_t keys[DIR_TEST_N];
    static const size_t homes[DIR_TEST_N] = {14, 15, 15, 0, 13, 15, 14};
    int found[DIR_TEST_N] = {0};
    /* Distinct page-aligned bases (never dereferenced) with the wanted homes. */
    const uintptr_t first = UINTPTR_MAX > UINT32_MAX ? (uintptr_t) (UINT64_C(1) << 40) : 0x10000000u;
    for (uintptr_t base = first, got = 0; got < DIR_TEST_N; base += BENDER_SLAB_PAGE_SIZE) {
        size_t h = bender_slab_dir_hash(base) & 15u;
        for (int k = 0; k < DIR_TEST_N; k++) {
            if (!found[k] && homes[k] == h) { keys[k] = base; found[k] = 1; got++; break; }
        }
    }
    static const int orders[4][DIR_TEST_N] = {
        {0, 1, 2, 3, 4, 5, 6}, {6, 5, 4, 3, 2, 1, 0}, {1, 3, 5, 0, 2, 4, 6}, {2, 0, 6, 1, 4, 3, 5}};
    for (int o = 0; o < 4; o++) {
        BenderSlabPage *tab[16] = {0};
        int present[DIR_TEST_N];
        ss->dir = tab;
        ss->dir_cap = 16;
        ss->dir_count = 0;
        for (int k = 0; k < DIR_TEST_N; k++) {
            REQUIRE(bender_slab_dir_insert((BenderSlabPage *) keys[k]));
            present[k] = 1;
        }
        REQUIRE(ss->dir == tab); /* no growth: the table stays small */
        /* Some entry sits below its home bucket: the run wrapped. */
        int wrapped = 0;
        for (size_t i = 0; i < 4; i++)
            if (NULL != tab[i] && (bender_slab_dir_hash((uintptr_t) tab[i]) & 15u) >= 13) wrapped = 1;
        REQUIRE(wrapped);
        dir_check(ss, keys, present);
        for (int r = 0; r < DIR_TEST_N; r++) {
            int k = orders[o][r];
            REQUIRE(bender_slab_dir_remove((BenderSlabPage *) keys[k]));
            present[k] = 0;
            REQUIRE(!bender_slab_dir_remove((BenderSlabPage *) keys[k]));
            dir_check(ss, keys, present);
        }
        for (int i = 0; i < 16; i++) REQUIRE(NULL == tab[i]);
    }
    ss->dir = saved_dir;
    ss->dir_cap = saved_cap;
    ss->dir_count = saved_count;
}

/* Step 2 (nursery design section 5.1): an inline young birth of generated
 * native code (bender_native_young_array through the cursor array
 * bender_young_native_cursor hands out) is exactly the runtime's birth: the
 * same object header, capacity and element storage, and, once the cursor
 * pages are synced, the same charges to every collection counter. Also: the
 * cursor array is refused under a construction override (fail closed). */
typedef struct { size_t nursery, total, young, next, blocks; } NativeSnap;
static NativeSnap native_snap(BenderFiber *f) {
    bender_young_sync(f);
    NativeSnap s = {f->gc_nursery_bytes, f->gc_total_bytes, bender_vm.gc_young_bytes,
                    bender_vm.next_collection, bender_vm.block_count};
    return s;
}
static int native_snap_delta_eq(NativeSnap a0, NativeSnap a1, NativeSnap b0, NativeSnap b1) {
    return a1.nursery - a0.nursery == b1.nursery - b0.nursery && a1.total - a0.total == b1.total - b0.total &&
           a1.young - a0.young == b1.young - b0.young && a1.next - a0.next == b1.next - b0.next &&
           a1.blocks - a0.blocks == b1.blocks - b0.blocks;
}

/* AI-authored: the native inline tiers require eight-byte elements at
 * offset 32. A different ABI must refuse every inline attempt. Exercise
 * the same real constructors and accounting in both cases. */
static char **checked_cursor(BenderFiber *f) {
    char **top = bender_young_native_cursor(f);
    int compatible = BENDER_ARRAY_INLINE_OFFSET == BENDER_NA_ARRAY_INLINE_OFFSET &&
                     sizeof(Bender) == 8;
    REQUIRE(top == (compatible ? f->young_top : NULL));
    return top;
}

static Bender cfun_native_births(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    BenderFiber *f = bender_vm.fiber;
    REQUIRE(NULL != f && NULL == f->proc && !f->heap_strict);
    /* Past the shy threshold, so the fiber has young cursors. */
    for (int i = 0; i < 200; i++) (void) bender_array(2);
    char **yt = checked_cursor(f);
    bender_vm.gc_alloc_ctx = f;
    REQUIRE(NULL == bender_young_native_cursor(f));
    bender_vm.gc_alloc_ctx = NULL;
    Bender three[3] = {bender_wrap_nil(), bender_wrap_true(), bender_wrap_number(3)};
    for (int32_t n = 1; n <= 8; n++) {
        /* array/new-filled n: bender_array(n) versus the inline birth. */
        int inline_hits = 0;
        NativeSnap a0 = native_snap(f);
        BenderArray *ra = NULL;
        for (int i = 0; i < 1000; i++) ra = bender_array(n);
        NativeSnap a1 = native_snap(f);
        BenderArray *na = NULL;
        for (int i = 0; i < 1000; i++) {
            na = bender_native_young_array(f, yt, n, sizeof(BenderArray) + (size_t) n * sizeof(Bender));
            if (NULL != na) inline_hits++;
            else na = bender_array(n);
        }
        NativeSnap a2 = native_snap(f);
        REQUIRE(yt ? inline_hits > 900 : inline_hits == 0);
        REQUIRE(native_snap_delta_eq(a0, a1, a1, a2));
        REQUIRE(ra->gc.flags == na->gc.flags && ra->capacity == na->capacity && ra->count == na->count);
        if (yt) REQUIRE((char *) ra->data - (char *) ra == (char *) na->data - (char *) na);
        /* mkarr n: bender_array_n versus the inline birth (header charge). */
        int32_t k = n < 3 ? n : 3;
        NativeSnap b0 = native_snap(f);
        for (int i = 0; i < 1000; i++) ra = bender_array_n(three, k);
        NativeSnap b1 = native_snap(f);
        for (int i = 0; i < 1000; i++) {
            na = bender_native_young_array(f, yt, k, sizeof(BenderArray));
            if (NULL != na) {
                na->count = k;
                memcpy(na->data, three, (size_t) k * sizeof(Bender));
            } else {
                na = bender_array_n(three, k);
            }
        }
        NativeSnap b2 = native_snap(f);
        REQUIRE(native_snap_delta_eq(b0, b1, b1, b2));
        REQUIRE(ra->gc.flags == na->gc.flags && ra->capacity == na->capacity && ra->count == na->count);
        REQUIRE(0 == memcmp(ra->data, na->data, (size_t) k * sizeof(Bender)));
    }
    /* Outside the inline tiers the inline path declines. */
    REQUIRE(NULL == bender_native_young_array(f, yt, 0, sizeof(BenderArray)));
    REQUIRE(NULL == bender_native_young_array(f, yt, 9, sizeof(BenderArray)));
    REQUIRE(NULL == bender_native_young_array(f, NULL, 2, sizeof(BenderArray)));
    return bender_wrap_nil();
}

static Bender cfun_stats(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    BenderKV *kv = bender_struct_begin(11);
    bender_struct_put(kv, bender_ckeywordv("pages"), bender_wrap_number((double) ss->young_pages));
    bender_struct_put(kv, bender_ckeywordv("resets"), bender_wrap_number((double) ss->young_resets));
    bender_struct_put(kv, bender_ckeywordv("promoted"), bender_wrap_number((double) ss->young_promoted));
    bender_struct_put(kv, bender_ckeywordv("orphans"), bender_wrap_number((double) ss->young_orphan_pages));
    bender_struct_put(kv, bender_ckeywordv("reserve"), bender_wrap_number((double) ss->young_reserve_n));
    bender_struct_put(kv, bender_ckeywordv("young-objects"), bender_wrap_number((double) bender_young_total()));
    bender_struct_put(kv, bender_ckeywordv("blocks"), bender_wrap_number((double) bender_vm.block_count));
    bender_struct_put(kv, bender_ckeywordv("arena"), bender_wrap_number((double) ss->arena_on));
    bender_struct_put(kv, bender_ckeywordv("fallback"), bender_wrap_number((double) ss->young_fallback_pages));
    bender_struct_put(kv, bender_ckeywordv("returned"), bender_wrap_number((double) ss->young_fallback_returned));
    return bender_wrap_struct(bender_struct_end(kv));
}

static Bender cfun_fiber_minor(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    bender_collect_fiber_minor(bender_vm.fiber);
    return bender_wrap_nil();
}

/* AI-authored Step 5.5 fixture. Exercise a closed cursor with dead slots,
 * then a child born one minor later whose only root is its old parent. */
static Bender cfun_partial_cursor(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    BenderFiber *f = bender_vm.fiber;
    for (int i = 0; i < 200; i++) (void) bender_array(2);
    char **top = checked_cursor(f);

    size_t size = sizeof(BenderArray) + 2 * sizeof(Bender);
    BenderArray *live = bender_array(2);
    BenderArray *dead = bender_array(2);
    /* The first allocation can take the last slot on the preceding page. */
    if (bender_slab_page_for(live) != bender_slab_page_for(dead)) {
        live = dead;
        dead = bender_array(2);
    }
    BenderSlabPage *page = bender_slab_page_for(live);
    REQUIRE(NULL != page && page->cursor && page->kind == BENDER_PAGE_YOUNG);
    REQUIRE(page == bender_slab_page_for(dead));
    Bender root = bender_wrap_array(live);
    bender_gcroot(root);
    bender_array_push(live, bender_wrap_integer(42));
    /* The dead sibling spills to separately allocated storage and refers
     * to younger objects. A later sweep must deinit it without tracing it. */
    for (int i = 0; i < 16; i++) bender_array_push(dead, bender_wrap_table(bender_table(0)));

    bender_collect_fiber_minor(f);
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (ss->gen_on) {
        REQUIRE(page->aging && page->cursor && page->kind == BENDER_PAGE_YOUNG);
        REQUIRE((live->gc.flags & BENDER_MEM_YOUNG) && !bender_gc_reachable(&live->gc));
        int32_t extent = page->bump;
        size_t blocks = bender_vm.block_count;
        bender_young_sync(f);
        REQUIRE(page->bump == extent);
        REQUIRE(blocks == bender_vm.block_count);
    }
    REQUIRE(NULL == bender_native_young_array(f, top, 2, size));
    BenderArray *fresh = bender_array(2);
    bender_array_push(fresh, bender_wrap_integer(73));
    bender_array_push(live, bender_wrap_array(fresh));
    bender_collect_fiber_minor(f);
    if (ss->gen_on) {
        REQUIRE(live->gc.flags & BENDER_MEM_OLD);
        REQUIRE(live->gc.flags & BENDER_MEM_REMEMBERED);
        REQUIRE(!(fresh->gc.flags & BENDER_MEM_OLD));
        REQUIRE(!(live->gc.flags & BENDER_MEM_EPOCH_MASK));
        bender_collect_fiber_minor(f);
        REQUIRE(fresh->gc.flags & BENDER_MEM_OLD);
        REQUIRE(!(live->gc.flags & BENDER_MEM_REMEMBERED));
    }
    bender_collect();
    REQUIRE(live->count == 2 && bender_unwrap_array(live->data[1]) == fresh);
    REQUIRE(fresh->count == 1 && bender_unwrap_integer(fresh->data[0]) == 73);
    REQUIRE(bender_slab_page_for(live) == page);
    REQUIRE(bender_unwrap_integer(live->data[0]) == 42);
    bender_gcunroot(root);
    return bender_wrap_nil();
}

static Bender cfun_global_minor(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    bender_collect_minor();
    return bender_wrap_nil();
}

static Bender cfun_retire(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    bender_fiber_gc_retire_lists(bender_unwrap_fiber(argv[0]));
    return bender_wrap_nil();
}

/* Forced stamp-log overflow: the next outermost partial collection falls back to
 * bender_clear_all_reachable_bits, which must walk the young chains too. */
static Bender cfun_force_overflow(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    bender_stamp_log_overflow = 1;
    return bender_wrap_nil();
}

static Bender cfun_weak_lost(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    bender_vm.gc_weak_lost = bender_unwrap_boolean(argv[0]) ? 1 : 0;
    return bender_wrap_nil();
}

static void run(BenderTable *env, const char *name, const char *code) {
    Bender out;
    BenderSignal sig = bender_dostring(env, code, name, &out);
    if (sig != BENDER_SIGNAL_OK) {
        fprintf(stderr, "scenario %s raised an error\n", name);
        exit(1);
    }
}

/* Survivors across fiber minors, a global minor and a major. Every
 * young-eligible type is built, a scattered fifth survives, and pointer-keyed
 * table lookups must keep working through the promotion. `keep` is built by
 * its own top-level form's fiber; `junk` lives on the collecting fiber's own
 * young pages, so its check pins the fiber minor's young sweep directly
 * (since G4 no young birth reuses a hole, so a wrongly freed slot is not
 * necessarily overwritten). */
static const char *scenario_survivors =
    "(defn build [n]\n"
    "  (def keep @[])\n"
    "  (for i 0 n\n"
    "    (def a @[i (* i 2)])\n"
    "    (def t (tuple i (+ i 1)))\n"
    "    (def s (string \"s\" i))\n"
    "    (def f (fn [] i))\n"
    "    (when (= 0 (% i 5)) (array/push keep @[a t s f i])))\n"
    "  keep)\n"
    "(defn check [keep n tag]\n"
    "  (assert (= (length keep) (/ n 5)) (string tag \": length\"))\n"
    "  (for k 0 (length keep)\n"
    "    (def i (* 5 k))\n"
    "    (def e (keep k))\n"
    "    (assert (= ((e 0) 0) i) (string tag \": array \" k))\n"
    "    (assert (= ((e 0) 1) (* i 2)) (string tag \": array2 \" k))\n"
    "    (assert (= ((e 1) 1) (+ i 1)) (string tag \": tuple \" k))\n"
    "    (assert (= (e 2) (string \"s\" i)) (string tag \": string \" k))\n"
    "    (assert (= ((e 3)) i) (string tag \": function \" k))\n"
    "    (assert (= (e 4) i) (string tag \": int \" k))))\n"
    "(def n 30000)\n"
    "(def keep (build n))\n"
    "(def idx @{})\n"
    "(each e keep (put idx (e 0) (e 4)))\n"
    "(test/fiber-minor)\n"
    "(check keep n \"minor 1\")\n"
    "(each e keep (assert (= (idx (e 0)) (e 4)) \"pointer-keyed lookup after promotion\"))\n"
    "(for r 0 20\n"
    "  (def junk (build 3000))\n"
    "  (when (= 0 (% r 3)) (test/force-overflow))\n"
    "  (test/fiber-minor)\n"
    "  (check junk 3000 (string \"junk round \" r))\n"
    "  (check keep n (string \"round \" r)))\n"
    "(test/global-minor)\n"
    "(check keep n \"global minor\")\n"
    "(each e keep (assert (= (idx (e 0)) (e 4)) \"pointer-keyed lookup after global minor\"))\n"
    "(gccollect)\n"
    "(check keep n \"major\")\n"
    "(each e keep (assert (= (idx (e 0)) (e 4)) \"pointer-keyed lookup after major\"))\n"
    "(def st (test/stats))\n"
    "(assert (> (st :resets) 0) \"all-dead pages were reset\")\n"
    "(assert (> (st :promoted) 0) \"partial pages were promoted\")\n"
    "(assert (<= (st :reserve) 128) \"the reserve is capped\")\n"
    "(assert (<= (st :young-objects) (st :blocks)) \"young objects are part of the block count\")\n";

/* An ev task that dies with live young objects (orphans), a small task below
 * the attach threshold, then a global minor and a major. The tasks build
 * 10-tuples (the 128-byte class), which the earlier scenario leaves without
 * free-list holes, so their births are young (a hole would be filled
 * listed) and the handed-over chains hold objects. */
static const char *scenario_orphans =
    "(def out @[])\n"
    "(defn work [n]\n"
    "  (def keep @[])\n"
    "  (for i 0 n (def a (tuple i i i i i i i i i i)) (when (= 0 (% i 3)) (array/push keep a)))\n"
    "  keep)\n"
    "(defn task [n]\n"
    "  (def f (fiber/new (fn [] (work n))))\n"
    "  (def r (resume f))\n"
    "  (test/retire f)\n"
    "  r)\n"
    "(array/push out (task 20000))\n"
    "(array/push out (task 10))\n"
    "(array/push out (task 5000))\n"
    "(def st (test/stats))\n"
    "(assert (> (st :orphans) 0) \"retired fibers handed their chains over\")\n"
    "(assert (> (st :young-objects) 0) \"the orphan chains hold young objects\")\n"
    "(assert (= (length out) 3) \"tasks finished\")\n"
    "(test/global-minor)\n"
    "(test/global-minor)\n"
    "(each keep out\n"
    "  (for k 0 (length keep) (assert (= ((keep k) 0) (* 3 k)) \"orphan survivor intact\")))\n"
    "(gccollect)\n"
    "(each keep out\n"
    "  (for k 0 (length keep) (assert (= ((keep k) 1) (* 3 k)) \"orphan survivor intact after major\")))\n"
    /* A major sweeps the orphans before the globals, and the globals sweep
     * can free a dead fiber (an earlier top-level form's) that then hands
     * its own young chain over. The major has already reset that chain, so
     * its empty head goes to the reserve, not to the orphans: one major
     * resolves every orphan. */
    "(do (gccollect)\n"
    "  (assert (= 0 ((test/stats) :orphans)) \"orphans resolved\"))\n";

/* A forced weak overflow: minors leave young pages alone; the major resolves
 * them and the survivors are intact. */
static const char *scenario_weak_lost =
    "(for i 0 400000 (def hole-eater @[i i]))\n"
    "(def keep @[])\n"
    "(for i 0 20000 (def a @[i i]) (when (= 0 (% i 4)) (array/push keep a)))\n"
    "(def before (test/stats))\n"
    "(test/weak-lost true)\n"
    "(test/fiber-minor)\n"
    "(test/global-minor)\n"
    "(def during (test/stats))\n"
    "(assert (> (before :pages) 0) \"young pages exist before the overflow\")\n"
    "(assert (= (before :resets) (during :resets)) \"no reset while weak entries are lost\")\n"
    "(assert (= (before :promoted) (during :promoted)) \"no promotion while weak entries are lost\")\n"
    "(for k 0 (length keep) (assert (= ((keep k) 0) (* 4 k)) \"survivor intact (weak lost)\"))\n"
    "(test/weak-lost false)\n"
    "(gccollect)\n"
    "(for k 0 (length keep) (assert (= ((keep k) 0) (* 4 k)) \"survivor intact after the major\"))\n"
    "(def after ((test/stats) :resets))\n"
    "(def after-p ((test/stats) :promoted))\n"
    "(assert (> (+ after after-p) (+ (before :resets) (before :promoted))) \"the major resolved the pages\")\n";

/* More dead young pages than the reserve holds, reset by one fiber minor:
 * the excess leaves the reserve (arena pages back to the arena, fallback
 * pages out of the directory and freed), and the heap verifier's directory
 * count still matches. */
static const char *scenario_reserve_cap =
    "(do\n"
    "  (def before (test/stats))\n"
    "  (def interval (gcinterval))\n"
    "  (gcsetinterval 0x7fffffff)\n"
    "  (for i 0 120000 (def a @[i i]) (def t (tuple i i)))\n"
    "  (test/fiber-minor)\n"
    "  (gcsetinterval interval)\n"
    "  (def after (test/stats))\n"
    "  (assert (<= (after :reserve) 128) \"the reserve is capped\")\n"
    "  (when (= 0 (after :arena))\n"
    "    (assert (> (after :returned) (before :returned)) \"fallback pages past the cap were freed\")\n"
    "    (assert (<= (after :fallback) (+ (after :pages) (after :reserve))) \"fallback count bounded\")))\n";

int main(void) {
    test_layout();
    REQUIRE(bender_init() == 0);
    BenderTable *env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    test_dir_remove();
    bender_def(env, "test/stats", bender_wrap_cfunction(cfun_stats), NULL);
    bender_def(env, "test/fiber-minor", bender_wrap_cfunction(cfun_fiber_minor), NULL);
    bender_def(env, "test/global-minor", bender_wrap_cfunction(cfun_global_minor), NULL);
    bender_def(env, "test/weak-lost", bender_wrap_cfunction(cfun_weak_lost), NULL);
    bender_def(env, "test/retire", bender_wrap_cfunction(cfun_retire), NULL);
    bender_def(env, "test/force-overflow", bender_wrap_cfunction(cfun_force_overflow), NULL);
    bender_def(env, "test/native-births", bender_wrap_cfunction(cfun_native_births), NULL);
    bender_def(env, "test/partial-cursor", bender_wrap_cfunction(cfun_partial_cursor), NULL);
    run(env, "native-births", "(test/native-births)");
    run(env, "partial-cursor", "(test/partial-cursor)");
    run(env, "survivors", scenario_survivors);
    run(env, "orphans", scenario_orphans);
    run(env, "weak-lost", scenario_weak_lost);
    run(env, "reserve-cap", scenario_reserve_cap);
    bender_gcunroot(bender_wrap_table(env));
    bender_collect();
    bender_deinit();
    printf("young pages: ok\n");
    return 0;
}
