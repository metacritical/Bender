/* AI-authored contract test for the two VM teardowns (make test-fast-exit).
 *
 *   embedder   bender_deinit(): every finalizer runs exactly once, every heap
 *              list and the slab state are gone, malloc'd heap memory is
 *              returned, and the VM can be initialized and used again.
 *   exit       bender_deinit_for_exit() (BENDER_FULL_TEARDOWN=0 forces it
 *              even in sanitizer builds): every finalizer runs exactly once,
 *              but the heap's malloc'd memory is left in place.
 *   exit-full  bender_deinit_for_exit() under BENDER_FULL_TEARDOWN=1: the
 *              kill switch gives exactly the embedder teardown.
 *   exit-default  bender_deinit_for_exit() with BENDER_FULL_TEARDOWN unset:
 *              the exit path in ordinary builds, the full teardown in
 *              ASan/LSan builds (BENDER_TEARDOWN_SANITIZED, compile time).
 *
 * Each mode prints the finalizer order on stdout; the Makefile requires all
 * of them to be identical, so the exit path keeps the full teardown's order.
 * Objects are live on the root fiber, in a suspended fiber, and dead in the
 * GC quarantine at teardown; rooted threaded channels (registry teardown:
 * gcperthread + decref + gc) must also finalize exactly once in every mode. Run with BENDER_LANES=0 for determinism. */
#include "../../src/core/bender-features.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* AI-authored exact accounting for weak backing storage, also under ASan. */
#define MAX_WEAK 4096
static void *weak_data[MAX_WEAK];
static int weak_freed[MAX_WEAK], weak_n, weak_free_n;
static void weak_tracking_free(void *p) {
    if (p) {
        for (int i = 0; i < weak_n; i++) {
            if (weak_data[i] == p && !weak_freed[i]) {
                weak_freed[i] = 1;
                weak_free_n++;
                break;
            }
        }
    }
    free(p);
}
#define bender_free(P) weak_tracking_free(P)
#include FAST_EXIT_AMALGAMATION

static void track_weak(void *p) {
    assert(p && weak_n < MAX_WEAK);
    weak_data[weak_n++] = p;
}

static Bender cfun_weak_backing(int32_t argc, Bender *argv) {
    (void) argv;
    bender_fixarity(argc, 0);
    BenderArray *a = bender_array_weak(32);
    track_weak(a->data);
    bender_array_push(a, bender_wrap_integer(42));
    bender_gcroot(bender_wrap_array(a));
    BenderTable *tables[] = {bender_table_weakk(32),
                            bender_table_weakv(32), bender_table_weakkv(32)};
    for (int i = 0; i < 3; i++) {
        track_weak(tables[i]->data);
        bender_table_put(tables[i], bender_wrap_integer(1), bender_wrap_integer(42));
        bender_gcroot(bender_wrap_table(tables[i]));
    }
    return bender_wrap_nil();
}

#if defined(__APPLE__)
#include <malloc/malloc.h>
static long long heap_in_use(void) {
    malloc_statistics_t st;
    malloc_zone_statistics(NULL, &st);
    return (long long) st.size_in_use;
}
#define HAVE_HEAP_IN_USE 1
#elif defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
#include <malloc.h>
static long long heap_in_use(void) {
    struct mallinfo2 mi = mallinfo2();
    return (long long) mi.uordblks + (long long) mi.hblkhd;
}
#define HAVE_HEAP_IN_USE 1
#else
#define HAVE_HEAP_IN_USE 0
static long long heap_in_use(void) { return 0; }
#endif
/* Sanitizer allocators keep their own books; skip the byte checks there. */
#if BENDER_TEARDOWN_SANITIZED
#undef HAVE_HEAP_IN_USE
#define HAVE_HEAP_IN_USE 0
#endif

#define MAXID 4096
static int created, finalized[MAXID], perthread[MAXID];
static int gc_log[MAXID], pt_log[MAXID], gc_n, pt_n;
static BenderAbstractType counted_type;

static int counted_gc(void *p, size_t n) {
    /* Weak backing must outlive the abstract-finalizer phase. */
    assert(weak_free_n == 0);
    int id = *(int *) p;
    (void) n;
    assert(id >= 0 && id < MAXID);
    assert(++finalized[id] == 1);
    gc_log[gc_n++] = id;
    return 0;
}
static int counted_perthread(void *p, size_t n) {
    int id = *(int *) p;
    (void) n;
    assert(id >= 0 && id < MAXID);
    assert(++perthread[id] == 1);
    pt_log[pt_n++] = id;
    return 0;
}
/* Threaded channels: the real hooks, counted (as test-abstract-finalizers). */
#define NCH 64
static BenderAbstractType counted_channel_type;
static void *channels[NCH];
static int ch_finalized[NCH], ch_perthread[NCH], ch_gc_n, ch_pt_n;
static int channel_id(void *p) {
    for (int i = 0; i < NCH; i++) if (channels[i] == p) return i;
    assert(0 && "unknown channel");
    return -1;
}
static int channel_gc(void *p, size_t n) {
    assert(++ch_finalized[channel_id(p)] == 1);
    ch_gc_n++;
    return bender_channel_type.gc(p, n);
}
static int channel_perthread(void *p, size_t n) {
    assert(++ch_perthread[channel_id(p)] == 1);
    ch_pt_n++;
    return bender_channel_type.gcperthread(p, n);
}

static Bender cfun_counted(int32_t argc, Bender *argv) {
    bender_fixarity(argc, 1);
    int id = bender_getinteger(argv, 0);
    assert(id >= 0 && id < MAXID);
    /* Odd ids take the malloc large path, even ids a slab slot. */
    int *p = bender_abstract(&counted_type, id % 2 ? 2048 : sizeof(int));
    *p = id;
    created++;
    return bender_wrap_abstract(p);
}

static const char *workload =
    "(weak-backing)\n"
    "(def keep @[])\n"
    "(for i 0 200 (array/push keep (counted i)))\n"
    /* ~16 MB of malloc'd array storage: the byte signal for freeing. */
    "(def bulk @[])\n"
    "(for i 0 20000 (array/push bulk (array/new-filled 100 i)))\n"
    "(def suspended (fiber/new (fn [] (for i 200 400 (array/push keep (counted i)))\n"
    "                                 (weak-backing)\n"
    "                                 (yield :parked)\n"
    "                                 (array/push keep (counted 3000)))))\n"
    "(resume suspended)\n"
    /* Dead before teardown: finalized by collection or the quarantine. */
    "(for i 400 600 (counted i))\n"
    "(gccollect)\n"
    "(for i 600 800 (counted i))\n"
    "(def t @{})\n"
    "(for i 0 5000 (put t i (string \"key-\" i)))\n"
    ":done\n";

static void reset_counts(void) {
    created = gc_n = pt_n = 0;
    weak_n = weak_free_n = 0;
    memset(weak_freed, 0, sizeof(weak_freed));
    ch_gc_n = ch_pt_n = 0;
    memset(ch_finalized, 0, sizeof(ch_finalized));
    memset(ch_perthread, 0, sizeof(ch_perthread));
    memset(finalized, 0, sizeof(finalized));
    memset(perthread, 0, sizeof(perthread));
}

static BenderTable *setup(void) {
    assert(!bender_init());
    BenderTable *env = bender_core_env(NULL);
    bender_def(env, "weak-backing", bender_wrap_cfunction(cfun_weak_backing), NULL);
    /* No current fiber: cover the global weak list as well. */
    cfun_weak_backing(0, NULL);
    bender_def(env, "counted", bender_wrap_cfunction(cfun_counted), NULL);
    return env;
}

static void run_workload(BenderTable *env) {
    Bender out;
    assert(!bender_dostring(env, workload, "fast-exit-teardown", &out));
    assert(bender_checktype(out, BENDER_KEYWORD));
    for (int i = 0; i < NCH; i++) {
        BenderChannel *c = bender_channel_make_threaded(2);
        channels[i] = c;
        bender_abstract_head(c)->type = &counted_channel_type;
        assert(!bender_channel_give(c, bender_wrap_integer(i)));
        bender_gcroot(bender_wrap_abstract(c));
    }
}

static void check_all_finalized(const char *label) {
    fprintf(stderr, "%s: created=%d gc=%d perthread=%d\n", label, created, gc_n, pt_n);
    assert(created == 800);
    assert(gc_n == created && pt_n == created);
    fprintf(stderr, "%s: threaded channels=%d gc=%d perthread=%d\n", label, NCH, ch_gc_n, ch_pt_n);
    assert(ch_gc_n == NCH && ch_pt_n == NCH);
}

static void print_order(void) {
    int i;
    printf("gc");
    for (i = 0; i < gc_n; i++) printf(" %d", gc_log[i]);
    printf("\npt");
    for (i = 0; i < pt_n; i++) printf(" %d", pt_log[i]);
    printf("\n");
}

static void check_heap_gone(void) {
    fprintf(stderr, "weak backing: allocated=%d freed=%d\n", weak_n, weak_free_n);
    assert(weak_n == 12 && weak_free_n == weak_n);
    assert(NULL == bender_vm.blocks);
    assert(NULL == bender_vm.string_blocks);
    assert(NULL == bender_vm.weak_blocks);
    assert(NULL == bender_vm.slab_state);
    assert(0 == bender_vm.gc_quarantine_count);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "embedder";
    int embedder = !strcmp(mode, "embedder");
    int exit_fast = !strcmp(mode, "exit");
    int exit_full = !strcmp(mode, "exit-full");
    int exit_default = !strcmp(mode, "exit-default");
    /* Whether this run must take the exit path (free nothing). */
    int expect_fast = exit_fast || (exit_default && !BENDER_TEARDOWN_SANITIZED);
    assert(embedder || exit_fast || exit_full || exit_default);
    /* Use the same CRT environment that getenv reads on Windows.
     * An empty value removes the variable. AI-authored by OpenAI GPT-6.3 Astra. */
    if (!embedder) {
        const char *value = exit_fast ? "0" : exit_full ? "1" : "";
#ifdef BENDER_WINDOWS
        int status = _putenv_s("BENDER_FULL_TEARDOWN", value);
#else
        int status = exit_default ? unsetenv("BENDER_FULL_TEARDOWN") :
                     setenv("BENDER_FULL_TEARDOWN", value, 1);
#endif
        assert(!status);
        const char *actual = getenv("BENDER_FULL_TEARDOWN");
        assert(exit_default ? !actual : actual && !strcmp(actual, value));
    }
    counted_type.name = "test/fast-exit-counted";
    counted_type.gc = counted_gc;
    counted_type.gcperthread = counted_perthread;
    counted_channel_type = bender_channel_type;
    counted_channel_type.gc = channel_gc;
    counted_channel_type.gcperthread = channel_perthread;

    long long b0 = heap_in_use();
    BenderTable *env = setup();
    run_workload(env);
    long long b1 = heap_in_use();
    assert(gc_n < created); /* most objects are still live */
    if (embedder) bender_deinit();
    else bender_deinit_for_exit();
    long long b2 = heap_in_use();
    check_all_finalized(mode);
    print_order();
    fflush(stdout);
    if (HAVE_HEAP_IN_USE) {
        long long grown = b1 - b0, kept = b2 - b0;
        fprintf(stderr, "%s: heap bytes grown by run=%lld still in use after teardown=%lld\n",
                mode, grown, kept);
        assert(grown > 8 * 1024 * 1024);
        if (expect_fast) assert(kept > grown * 9 / 10);  /* nothing freed */
        else assert(kept < grown / 10);                 /* everything freed */
    }
    if (expect_fast) {
        assert(weak_n == 12 && weak_free_n == 0);
        /* Lists are detached so nothing can finalize twice; the heap
         * itself stays mapped for the exiting process. The string heap
         * (no finalizers) is never walked: still listed only on this
         * path, which tells the two teardowns apart in any build. */
        assert(NULL == bender_vm.blocks);
        assert(NULL == bender_vm.slab_state);
        assert(NULL != bender_vm.string_blocks);
        return 0;
    }
    check_heap_gone();
    if (embedder) {
        /* The VM is reusable after a full teardown. */
        Bender out;
        reset_counts();
        env = setup();
        assert(!bender_dostring(env, "(+ 1 2)", "reinit", &out));
        assert(bender_checktype(out, BENDER_NUMBER) && bender_unwrap_number(out) == 3);
        run_workload(env);
        bender_deinit();
        check_all_finalized("embedder reinit");
        check_heap_gone();
    }
    return 0;
}
