/* AI-authored: core/tvec C test (docs/internals/flat-typed-vectors-design.md,
 * commit 1). Uses the amalgamation to inspect private payloads without
 * adding a public API.
 *
 * 1. Canonical-NaN rule: raw f64 and f32 payload bits that no Bender number
 *    can carry are written straight into the payload, then read back through
 *    bender_in, the call hook and tvec/get. Bits that decode as a number come
 *    back bit-for-bit; any other NaN comes back as the canonical NaN, so a
 *    payload can never forge a tagged value.
 * 2. The payload is never scanned: a major collection with one live
 *    100M-element :f64 tvec costs the same as with a 10-element one. With
 *    TVEC_BENCH_ARRAY=1 it also times a live 100M-element boxed array, whose
 *    cost scales with length (about 800 MB; off by default).
 * 3. A 100M-element vector is mmapped and lazily zeroed: creating it does
 *    not raise RSS; writing a prefix does; collecting it returns the pages.
 *
 * Prints the timings. Exit status 0 means every assertion held. */
#include "../../build/c/bender.c"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(__linux__)
#include <unistd.h>
#endif
#if defined(__APPLE__)
#include <mach/mach.h>
#endif

static BenderTable *env;

static Bender eval(const char *source) {
    Bender out;
    int status = bender_dostring(env, source, "test-tvec", &out);
    assert(0 == status);
    return out;
}

static uint64_t bits_of(Bender x) {
    double d = bender_unwrap_number(x);
    uint64_t u;
    memcpy(&u, &d, sizeof(u));
    return u;
}

/* Current resident set in bytes, or 0 when unknown on this platform. */
static size_t rss_now(void) {
#if defined(__APPLE__)
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (KERN_SUCCESS != task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                                  (task_info_t) &info, &count)) return 0;
    return (size_t) info.resident_size;
#elif defined(__linux__)
    FILE *f = fopen("/proc/self/statm", "r");
    unsigned long size = 0, resident = 0;
    if (NULL == f) return 0;
    if (2 != fscanf(f, "%lu %lu", &size, &resident)) resident = 0;
    fclose(f);
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0 || resident > SIZE_MAX / (size_t) page_size) return 0;
    return (size_t) resident * (size_t) page_size;
#else
    return 0;
#endif
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static int cmp_double(const void *a, const void *b) {
    double x = *(const double *) a, y = *(const double *) b;
    return x < y ? -1 : x > y;
}

/* Median of `reps` major collections with `live` rooted. */
static double major_ms(Bender live, int reps) {
    double t[64];
    assert(reps <= 64);
    bender_gcroot(live);
    bender_collect();
    for (int i = 0; i < reps; i++) {
        double t0 = now_ms();
        bender_collect();
        t[i] = now_ms() - t0;
    }
    assert(bender_gcunroot(live));
    qsort(t, (size_t) reps, sizeof(double), cmp_double);
    return t[reps / 2];
}

static void check_nan_rule(void) {
    static const struct {
        uint64_t bits;
        int keeps;  /* decodes as a number, so it must round-trip */
    } f64_cases[] = {
        {0x7FF8000000000000ull, 1},  /* canonical quiet NaN */
        {0xFFF8000000000000ull, 1},  /* negative quiet NaN */
        {0x7FF8000000001234ull, 1},  /* payload outside the tag bits */
        {0x7FF0000000000001ull, 1},  /* signalling NaN, tag bits zero */
        {0x7FF9000000000001ull, 0},  /* tag bits nonzero */
        {0xFFF9000000000001ull, 0},  /* read back as a boolean before */
        {0xFFFA000000000001ull, 0},  /* segfaulted ffi/read before */
        {0xFFFF800000000000ull, 0},  /* all tag bits set */
        {0x3FF0000000000000ull, 1},  /* 1.0, not a NaN */
    };
    size_t n = sizeof(f64_cases) / sizeof(f64_cases[0]);
    BenderTVec *v = tv_new(TV_F64, (int64_t) n);
    Bender vv = bender_wrap_abstract(v);
    bender_def(env, "nanv", vv, NULL);
    Bender canonical = bender_wrap_number_safe(NAN);
    for (size_t i = 0; i < n; i++) memcpy((uint64_t *) v->data + i, &f64_cases[i].bits, 8);
    for (size_t i = 0; i < n; i++) {
        Bender key = bender_wrap_integer((int32_t) i);
        Bender a = bender_in(vv, key);
        Bender b = bender_get(vv, key);
        char src[64];
        snprintf(src, sizeof(src), "(tvec/get nanv %d)", (int) i);
        Bender c = eval(src);
        snprintf(src, sizeof(src), "(nanv %d)", (int) i);
        Bender d = eval(src);
        Bender all[4] = {a, b, c, d};
        for (int k = 0; k < 4; k++) {
            assert(bender_checktype(all[k], BENDER_NUMBER));
            assert(bender_type(all[k]) == BENDER_NUMBER);
#ifdef BENDER_NANBOX_64
            uint64_t want = f64_cases[i].keeps ? f64_cases[i].bits : bits_of(canonical);
            assert(bits_of(all[k]) == want);
#endif
        }
    }
    /* Every element survives arithmetic and printing as a number. */
    Bender types = eval("(string/join (map |(string (type (+ $ 0))) (tvec/to-array nanv)) \" \")");
    assert(0 == strcmp((const char *) bender_unwrap_string(types),
                       "number number number number number number number number number"));

    static const uint32_t f32_bits[] = {0x7FC00000u, 0x7FC00001u, 0xFFC00000u, 0xFFFFFFFFu, 0x7F800001u};
    size_t m = sizeof(f32_bits) / sizeof(f32_bits[0]);
    BenderTVec *w = tv_new(TV_F32, (int64_t) m);
    memcpy(w->data, f32_bits, sizeof(f32_bits));
    for (size_t i = 0; i < m; i++) {
        Bender x = bender_in(bender_wrap_abstract(w), bender_wrap_integer((int32_t) i));
        assert(bender_type(x) == BENDER_NUMBER);
        float f;
        memcpy(&f, &f32_bits[i], 4);
        double wide = (double) f;
        uint64_t wb;
        memcpy(&wb, &wide, 8);
#ifdef BENDER_NANBOX_64
        Bender probe;
        probe.u64 = wb;
        uint64_t want = bender_nanbox_isnumber(probe) ? wb : bits_of(canonical);
        assert(bits_of(x) == want);
#endif
    }
    printf("nan rule: %zu f64 and %zu f32 payloads ok\n", n, m);
}

#ifdef TVEC_TEST_SCAN_MUTATION
/* Test-only negative control: emulate a collector that walks each slot. */
static volatile uint64_t scan_sink;
static int scan_payload(void *p, size_t size) {
    BenderTVec *v = p;
    const volatile uint64_t *data = v->data;
    uint64_t bits = 0;
    (void) size;
    for (int64_t i = 0; i < v->length; i++) bits ^= data[i];
    scan_sink = bits;
    return 0;
}
static BenderAbstractType scan_type;
static void enable_scan_mutation(BenderTVec *v) {
    scan_type = tv_type;
    scan_type.gcmark = scan_payload;
    bender_abstract_head(v)->type = &scan_type;
}
#else
#define enable_scan_mutation(v) ((void)(v))
#endif

static void check_gc_and_rss(void) {
    const int64_t big = 100000000;
    BenderTVec *sv = tv_new(TV_F64, 10);
    assert(0 == ((uintptr_t) sv->data & 63));
    enable_scan_mutation(sv);
    double t_small = major_ms(bender_wrap_abstract(sv), 21);
    /* major_ms drops the only root; drain both normal and quarantine paths. */
    bender_collect();
    bender_collect();
    bender_collect();
    size_t rss0 = rss_now();
    BenderTVec *v = tv_new(TV_F64, big);
    Bender vv = bender_wrap_abstract(v);
    bender_gcroot(vv);
    assert(0 == ((uintptr_t) v->data & 63));
    assert(v->length == big && v->kind == TV_F64);
    size_t rss1 = rss_now();
    enable_scan_mutation(v);
    double t_big = major_ms(vv, 21);
    size_t rss2 = rss_now();
    printf("major gc, live f64 tvec: n=10 %.3f ms, n=100M %.3f ms (median of 21)\n", t_small, t_big);
    fflush(stdout);
    double limit = 3.0 * t_small > t_small + 2.0 ? 3.0 * t_small : t_small + 2.0;
    assert(t_big <= limit);
    if (rss0 && rss1 && rss2 && v->block->mapped) {
        printf("rss: before %.1f MB, after 100M f64 tvec %.1f MB, after collections %.1f MB\n",
               rss0 / 1e6, rss1 / 1e6, rss2 / 1e6);
        assert(rss1 < rss0 + 8u * 1024u * 1024u);
        assert(rss2 < rss0 + 16u * 1024u * 1024u);
        double *d = (double *) v->data;
        for (int64_t i = 0; i < 10000000; i++) d[i] = 1.0;
        size_t rss3 = rss_now();
        printf("rss: after writing 10M elements %.1f MB\n", rss3 / 1e6);
        if (rss3) assert(rss3 > rss2 + 60u * 1024u * 1024u);
        else printf("rss: write sample unavailable, skipped\n");
        assert(bender_gcunroot(vv));
        bender_collect();
        bender_collect();
        bender_collect();
        size_t rss4 = rss_now();
        printf("rss: after dropping it %.1f MB\n", rss4 / 1e6);
        if (rss3 && rss4) assert(rss4 + 60u * 1024u * 1024u < rss3);
        else printf("rss: collection sample unavailable, skipped\n");
    } else {
        printf("rss: unavailable or mapping disabled, skipped\n");
        assert(bender_gcunroot(vv));
    }
    if (getenv("TVEC_BENCH_ARRAY")) {
        BenderArray *a10 = bender_array(10);
        for (int i = 0; i < 10; i++) a10->data[i] = bender_wrap_number(0.5);
        a10->count = 10;
        double t_a10 = major_ms(bender_wrap_array(a10), 11);
        BenderArray *a = bender_array((int32_t) big);
        for (int64_t i = 0; i < big; i++) a->data[i] = bender_wrap_number(0.5);
        a->count = (int32_t) big;
        double t_a = major_ms(bender_wrap_array(a), 11);
        printf("major gc, live boxed array: n=10 %.3f ms, n=100M %.3f ms (median of 11)\n", t_a10, t_a);
        assert(t_a > 10.0 * t_big);
    }
}

int main(void) {
    bender_init();
    env = bender_core_env(NULL);
    bender_gcroot(bender_wrap_table(env));
    check_nan_rule();
    check_gc_and_rss();
    bender_deinit();
    printf("test-tvec: ok\n");
    return 0;
}
