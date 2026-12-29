/* AI-authored: garbage-collection statistics and the `gcstats` core
 * function.
 *
 * The collection entry points (gc_collect.c) time every collection; this
 * module keeps per-kind counts and times, a log2 pause histogram (for the
 * p50/p99/worst pause report games need), and the promoted-byte total that
 * the global minor's page aging reports. Everything is per VM (thread
 * local, like the VM itself) and costs a few counter updates per
 * collection; nothing is recorded per allocation. `(gcstats)` adds an
 * O(slab pages) heap census when it is called. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "gc.h"
#include "gc_internal.h"
#include "gc_young.h"
#include "gc_stats.h"
#include "util.h"
#endif

#ifndef BENDER_WINDOWS
#include <sys/resource.h>
#endif

typedef struct {
    uint64_t count[BENDER_GCS_KINDS];
    uint64_t ns[BENDER_GCS_KINDS];
    uint64_t max_ns[BENDER_GCS_KINDS];
    uint64_t hist[BENDER_GCS_BUCKETS];
    uint64_t pauses;
    uint64_t pause_max_ns;
    uint64_t promoted_bytes;
    int depth;
} BenderGCStats;

static BENDER_THREAD_LOCAL BenderGCStats bender_gcs;
uint64_t bender_gc_stats_begin(void) {
    bender_gcs.depth++;
    return bender_probe_now_ns();
}

void bender_gc_stats_end(int kind, uint64_t t0) {
    uint64_t ns = bender_probe_now_ns() - t0;
    bender_gcs.depth--;
    bender_gcs.count[kind]++;
    bender_gcs.ns[kind] += ns;
    if (ns > bender_gcs.max_ns[kind]) bender_gcs.max_ns[kind] = ns;
    if (bender_gcs.depth > 0) return;
    uint64_t us = ns / 1000;
    int b = 0;
    while (b < BENDER_GCS_BUCKETS - 1 && us >= ((uint64_t) 1 << b)) b++;
    bender_gcs.hist[b]++;
    bender_gcs.pauses++;
    if (ns > bender_gcs.pause_max_ns) bender_gcs.pause_max_ns = ns;
}

void bender_gc_stats_promoted(size_t bytes) {
    bender_gcs.promoted_bytes += bytes;
}

/* Upper bound, in milliseconds, of the histogram bucket holding the pause
 * at fraction q of all recorded pauses. */
static double bender_gcs_quantile_ms(double q) {
    if (0 == bender_gcs.pauses) return 0.0;
    uint64_t want = (uint64_t) (q * (double) bender_gcs.pauses);
    if (want >= bender_gcs.pauses) want = bender_gcs.pauses - 1;
    uint64_t seen = 0;
    for (int b = 0; b < BENDER_GCS_BUCKETS; b++) {
        seen += bender_gcs.hist[b];
        if (seen > want) {
            if (b == BENDER_GCS_BUCKETS - 1) return (double) bender_gcs.pause_max_ns / 1e6;
            double hi = (double) ((uint64_t) 1 << b) / 1000.0;
            double mx = (double) bender_gcs.pause_max_ns / 1e6;
            return hi < mx ? hi : mx;
        }
    }
    return (double) bender_gcs.pause_max_ns / 1e6;
}

static void bender_gcs_put(BenderKV *kv, const char *k, double v) {
    bender_struct_put(kv, bender_ckeywordv(k), bender_wrap_number(v));
}

BENDER_CORE_FN(bender_core_gcstats,
               "(gcstats)",
               "Garbage collector statistics for this VM, as a struct. Counts and "
               "total and longest times (ms) per collection kind: :majors, "
               ":minors (global minors), :fiber-minors (minors scoped to the "
               "allocating fiber) and :proc-collects (strict per-process "
               "collections), with :major-ms, :major-max-ms and so on. Pauses: "
               ":pauses, :pause-p50-ms and :pause-p99-ms (the upper bound of the "
               "histogram bucket holding that quantile), :pause-max-ms, and "
               ":pause-histogram, a tuple whose entry i counts pauses shorter than "
               "2^i microseconds (the last entry counts every longer pause). A "
               "collection nested in another counts as one pause. Heap: "
               ":promoted-bytes (bytes on slab pages that turned old), "
               ":heap-pages and :heap-bytes (slab pages in use), :old-pages, "
               ":slab-live-bytes (occupied slab slots), :blocks (listed objects), "
               ":live-blocks (survivors of the last major), :allocated-since-major "
               "(bytes charged since the last major) and :max-rss (peak resident "
               "bytes of the process, or nil where unavailable). Generational: "
               ":old-blocks, :old-bytes and :old-large-bytes (the tenured "
               "generation), :tenured (objects tenured so far), :rem-count and "
               ":rem-peak (the remembered log now and at its largest), "
               ":rem-sticky (log entries the last minor kept for a child that "
               "is never tenured) and :minor-marked (objects stamped by "
               "generational minors so far).") {
    (void) argv;
    bender_fixarity(argc, 0);
    size_t pages = 0, old_pages = 0, live_bytes = 0;
    BenderSlabState *ss = (BenderSlabState *) bender_vm.slab_state;
    if (NULL != ss) {
        for (int i = 0; i < BENDER_SLAB_NCLASSES; i++) {
            for (BenderSlabPage *p = ss->pages[i]; NULL != p; p = p->next) {
                pages++;
                if (p->age >= BENDER_SLAB_OLD_AGE) old_pages++;
                live_bytes += (size_t) p->live * bender_slab_classes[i];
            }
        }
    }
    static const char *names[BENDER_GCS_KINDS][3] = {
        {"majors", "major-ms", "major-max-ms"},
        {"minors", "minor-ms", "minor-max-ms"},
        {"fiber-minors", "fiber-minor-ms", "fiber-minor-max-ms"},
        {"proc-collects", "proc-collect-ms", "proc-collect-max-ms"},
    };
    BenderKV *kv = bender_struct_begin(4 * 3 + 18 + 6 + 8);
    for (int k = 0; k < BENDER_GCS_KINDS; k++) {
        bender_gcs_put(kv, names[k][0], (double) bender_gcs.count[k]);
        bender_gcs_put(kv, names[k][1], (double) bender_gcs.ns[k] / 1e6);
        bender_gcs_put(kv, names[k][2], (double) bender_gcs.max_ns[k] / 1e6);
    }
    bender_gcs_put(kv, "pauses", (double) bender_gcs.pauses);
    bender_gcs_put(kv, "pause-p50-ms", bender_gcs_quantile_ms(0.50));
    bender_gcs_put(kv, "pause-p99-ms", bender_gcs_quantile_ms(0.99));
    bender_gcs_put(kv, "pause-max-ms", (double) bender_gcs.pause_max_ns / 1e6);
    Bender *hist = bender_tuple_begin(BENDER_GCS_BUCKETS);
    for (int b = 0; b < BENDER_GCS_BUCKETS; b++)
        hist[b] = bender_wrap_number((double) bender_gcs.hist[b]);
    bender_struct_put(kv, bender_ckeywordv("pause-histogram"),
                      bender_wrap_tuple(bender_tuple_end(hist)));
    bender_gcs_put(kv, "promoted-bytes", (double) bender_gcs.promoted_bytes);
    bender_gcs_put(kv, "heap-pages", (double) pages);
    bender_gcs_put(kv, "heap-bytes", (double) pages * (double) BENDER_SLAB_PAGE_SIZE);
    bender_gcs_put(kv, "old-pages", (double) old_pages);
    bender_gcs_put(kv, "slab-live-bytes", (double) live_bytes);
    /* AI-authored (nursery Step 1): :blocks includes the unlisted young
     * objects (it is block_count); :listed-blocks is the heap-list count. */
    size_t young_blocks = bender_young_total();
    bender_gcs_put(kv, "blocks", (double) bender_vm.block_count);
    bender_gcs_put(kv, "listed-blocks", (double) (bender_vm.block_count - young_blocks));
    bender_gcs_put(kv, "young-pages", (NULL != ss) ? (double) ss->young_pages : 0.0);
    bender_gcs_put(kv, "young-resets", (NULL != ss) ? (double) ss->young_resets : 0.0);
    bender_gcs_put(kv, "young-promoted", (NULL != ss) ? (double) ss->young_promoted : 0.0);
    bender_gcs_put(kv, "young-orphans", (NULL != ss) ? (double) ss->young_orphan_pages : 0.0);
    bender_gcs_put(kv, "live-blocks", (double) bender_vm.gc_major_live_blocks);
    bender_gcs_put(kv, "allocated-since-major", (double) bender_vm.next_collection);
    /* AI-authored (G1 Step 5.4): the old generation and the remembered log. */
    bender_gcs_put(kv, "old-blocks", (NULL != ss) ? (double) ss->old_blocks : 0.0);
    bender_gcs_put(kv, "old-bytes", (NULL != ss) ? (double) ss->old_bytes : 0.0);
    bender_gcs_put(kv, "old-large-bytes", (NULL != ss) ? (double) ss->old_large_bytes : 0.0);
    bender_gcs_put(kv, "tenured", (NULL != ss) ? (double) ss->gen_tenured : 0.0);
    bender_gcs_put(kv, "rem-count", (NULL != ss) ? (double) ss->rem_count : 0.0);
    bender_gcs_put(kv, "rem-peak", (NULL != ss) ? (double) ss->rem_peak : 0.0);
    bender_gcs_put(kv, "rem-sticky", (NULL != ss) ? (double) ss->rem_sticky : 0.0);
    bender_gcs_put(kv, "minor-marked", (NULL != ss) ? (double) ss->minor_marked : 0.0);
    Bender rss = bender_wrap_nil();
#ifndef BENDER_WINDOWS
    struct rusage ru;
    if (0 == getrusage(RUSAGE_SELF, &ru)) {
#ifdef BENDER_APPLE
        rss = bender_wrap_number((double) ru.ru_maxrss);
#else
        rss = bender_wrap_number((double) ru.ru_maxrss * 1024.0);
#endif
    }
#endif
    bender_struct_put(kv, bender_ckeywordv("max-rss"), rss);
    return bender_wrap_struct(bender_struct_end(kv));
}

void bender_lib_gcstats(BenderTable *env) {
    BenderRegExt cfuns[] = {
        BENDER_CORE_REG("gcstats", bender_core_gcstats),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, cfuns);
}
