/* AI-authored standalone Stage 2A Darwin binding and forwarding sentinel.
 * No Bender objects or interposer dylib on this executable's link line. */
#define CFP_WEAK_CONTROLS
#include "compact-footprint-interpose.h"

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

/* The volatile function pointers are initialized by public-symbol fixups.
 * Every test call loads one afresh; accessed payloads are also volatile. */
#define CFP_CALLER(name) static __typeof__(&name) volatile call_##name = name;
CFP_SYMBOLS(CFP_CALLER)
#undef CFP_CALLER

#define CFP_NAME(name) [CFP_##name] = #name,
static const char *const symbol_names[] = {CFP_SYMBOLS(CFP_NAME)};
#undef CFP_NAME

#define ERRNO_CASES(X) \
    X(malloc_ok) X(calloc_ok) X(realloc_grow) X(realloc_fail) X(realloc_zero) \
    X(free_zero_object) X(free_calloc) X(posix_bad) X(posix_ok) X(free_posix) \
    X(aligned_bad) X(aligned_ok) X(free_aligned) X(free_null) \
    X(mmap_bad) X(mmap_reserve) X(mprotect_bad) X(mprotect_ok) \
    X(madvise_bad) X(madvise_ok) X(munmap_bad) X(munmap_ok)
#define ERRNO_ENUM(name) E_##name,
enum { ERRNO_CASES(ERRNO_ENUM) ERRNO_COUNT };
#undef ERRNO_ENUM
#define ERRNO_NAME(name) [E_##name] = #name,
static const char *const errno_names[] = {ERRNO_CASES(ERRNO_NAME)};
#undef ERRNO_NAME

enum { SENTINEL_ERRNO = EDOM, SEMANTIC_FAILURE = 2,
       CONTROL_FAILURE = 3, COVERAGE_FAILURE = 4 };

/* Save errno immediately after each result, with identical inputs in both
 * epochs. Success errno need not be prescribed by an API; compare it against
 * the observed inactive result. Check defined failure errno explicitly. */
#define OBSERVE(which, expression) do { \
    errno = SENTINEL_ERRNO; \
    expression; \
    observed[E_##which] = errno; \
} while (0)
#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

static int run_semantics(size_t page, int observed[ERRNO_COUNT]) {
    void *p, *q;
    OBSERVE(malloc_ok, p = call_malloc(32));
    CHECK(p);
    for (size_t i = 0; i < 32; ++i) ((volatile unsigned char *)p)[i] = (unsigned char)(i + 1);

    OBSERVE(realloc_grow, q = call_realloc(p, 256));
    CHECK(q);
    p = q;
    for (size_t i = 0; i < 32; ++i) CHECK(((volatile unsigned char *)p)[i] == i + 1);
    ((volatile unsigned char *)p)[255] = 0xab;

    OBSERVE(realloc_fail, q = call_realloc(p, SIZE_MAX));
    CHECK(!q && observed[E_realloc_fail] == ENOMEM);
    for (size_t i = 0; i < 32; ++i) CHECK(((volatile unsigned char *)p)[i] == i + 1);
    CHECK(((volatile unsigned char *)p)[255] == 0xab);
    ((volatile unsigned char *)p)[255] = 0xba;
    CHECK(((volatile unsigned char *)p)[255] == 0xba);
    /* Darwin documents a freeable minimum object, not C-portable realloc(0).
     * Do not read/write through its zero-request pointer or inspect old p. */
    OBSERVE(realloc_zero, q = call_realloc(p, 0));
    CHECK(q);
    OBSERVE(free_zero_object, call_free(q));

    OBSERVE(calloc_ok, p = call_calloc(19, 7));
    CHECK(p);
    for (size_t i = 0; i < 19 * 7; ++i) CHECK(((volatile unsigned char *)p)[i] == 0);
    OBSERVE(free_calloc, call_free(p));

    int r;
    unsigned char sentinel = 0;
    p = &sentinel;
    OBSERVE(posix_bad, r = call_posix_memalign(&p, 3, 96));
    CHECK(r == EINVAL && p == &sentinel && observed[E_posix_bad] == SENTINEL_ERRNO);
    OBSERVE(posix_ok, r = call_posix_memalign(&p, 64, 96));
    CHECK(r == 0 && p && ((uintptr_t)p % 64) == 0);
    ((volatile unsigned char *)p)[95] = 0xc1;
    CHECK(((volatile unsigned char *)p)[95] == 0xc1);
    OBSERVE(free_posix, call_free(p));

    OBSERVE(aligned_bad, p = call_aligned_alloc(3, 96));
    CHECK(!p && observed[E_aligned_bad] == EINVAL);
    OBSERVE(aligned_ok, p = call_aligned_alloc(64, 128));
    CHECK(p && ((uintptr_t)p % 64) == 0);
    ((volatile unsigned char *)p)[127] = 0xd2;
    CHECK(((volatile unsigned char *)p)[127] == 0xd2);
    OBSERVE(free_aligned, call_free(p));
    OBSERVE(free_null, call_free(NULL));

    OBSERVE(mmap_bad, p = call_mmap(NULL, 0, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0));
    CHECK(p == MAP_FAILED && observed[E_mmap_bad] == EINVAL);
    OBSERVE(mmap_reserve, p = call_mmap(NULL, page, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0));
    CHECK(p != MAP_FAILED);
    OBSERVE(mprotect_bad, r = call_mprotect((unsigned char *)p + 1, page, PROT_READ | PROT_WRITE));
    CHECK(r == -1 && observed[E_mprotect_bad] == EINVAL);
    OBSERVE(mprotect_ok, r = call_mprotect(p, page, PROT_READ | PROT_WRITE));
    CHECK(r == 0);
    volatile unsigned char *bytes = p;
    CHECK(bytes[0] == 0 && bytes[page - 1] == 0);
    bytes[0] = 0xe3;
    bytes[page - 1] = 0xf4;
    OBSERVE(madvise_bad, r = call_madvise(p, page, -1));
    CHECK(r == -1 && observed[E_madvise_bad] == EINVAL);
    OBSERVE(munmap_bad, r = call_munmap((unsigned char *)p + 1, page));
    CHECK(r == -1 && observed[E_munmap_bad] == EINVAL);
    CHECK(bytes[0] == 0xe3 && bytes[page - 1] == 0xf4);
    OBSERVE(madvise_ok, r = call_madvise(p, page, MADV_DONTNEED));
    CHECK(r == 0);
    OBSERVE(munmap_ok, r = call_munmap(p, page));
    CHECK(r == 0);
    return 0;
}
#undef OBSERVE
#undef CHECK

static int report_failure(int status, const char *phase, int line) {
    fprintf(stderr, "Stage 2A %s failed (line %d)\n", phase, line);
    return status;
}
#define REQUIRE(condition, status, phase) \
    do { if (!(condition)) return report_failure(status, phase, __LINE__); } while (0)

static int check_counts(const char *phase, const CfpSnapshot *s,
                        const uint64_t *expected, uint64_t nested, uint64_t foreign) {
    for (size_t i = 0; i < CFP_SYMBOL_COUNT; ++i) {
        uint64_t want = expected ? expected[i] : 0;
        if (s->calls[i] != want) {
            fprintf(stderr, "Stage 2A %s coverage: %s expected %" PRIu64 " observed %" PRIu64 "\n",
                    phase, symbol_names[i], want, s->calls[i]);
            return 0;
        }
    }
    if (s->nested != nested || s->foreign != foreign) {
        fprintf(stderr, "Stage 2A %s refusals: nested expected %" PRIu64 " observed %" PRIu64
                ", foreign expected %" PRIu64 " observed %" PRIu64 "\n",
                phase, nested, s->nested, foreign, s->foreign);
        return 0;
    }
    return 1;
}

typedef struct { int malloc_errno, free_errno, payload_ok; } Pair;

static Pair probe_pair(void) {
    errno = SENTINEL_ERRNO;
    void *p = call_malloc(24);
    Pair pair = { .malloc_errno = errno };
    if (!p) return pair;
    volatile unsigned char *payload = p;
    payload[23] = 0x5d;
    pair.payload_ok = payload[23] == 0x5d;
    errno = SENTINEL_ERRNO;
    call_free(p);
    pair.free_errno = errno;
    return pair;
}

static int pair_parity(Pair inactive, Pair rejected) {
    return inactive.payload_ok && rejected.payload_ok &&
           inactive.malloc_errno == rejected.malloc_errno && inactive.free_errno == rejected.free_errno;
}

typedef struct {
    atomic_int phase;
    Pair inactive, rejected;
    int arm_denied;
} Worker;
enum { WORKER_READY = 1, WORKER_RUN, WORKER_DONE, WORKER_FINISH };

static void await_phase(Worker *w, int phase) {
    /* Only one worker, and the runner has a wall-clock watchdog. No allocator,
     * condition-variable initialization, or thread exit during the epoch. */
    while (atomic_load_explicit(&w->phase, memory_order_acquire) != phase) (void)sched_yield();
}

static void set_phase(Worker *w, int phase) {
    atomic_store_explicit(&w->phase, phase, memory_order_release);
}

static void *foreign_worker(void *arg) {
    Worker *w = arg;
    w->arm_denied = !cfp_arm(); /* Try while inactive so owner rejection is required. */
    w->inactive = probe_pair();
    set_phase(w, WORKER_READY);
    await_phase(w, WORKER_RUN);
    w->rejected = probe_pair();
    set_phase(w, WORKER_DONE);
    await_phase(w, WORKER_FINISH);
    return NULL;
}

static int prove_foreign(CfpSnapshot *out) {
    Worker w = {0};
    pthread_t thread;
    REQUIRE(pthread_create(&thread, NULL, foreign_worker, &w) == 0, CONTROL_FAILURE, "pthread_create");
    await_phase(&w, WORKER_READY);
    int armed = cfp_arm();
    set_phase(&w, WORKER_RUN);
    await_phase(&w, WORKER_DONE);
    int stopped = cfp_snapshot(out, 1);
    set_phase(&w, WORKER_FINISH);
    REQUIRE(pthread_join(thread, NULL) == 0, CONTROL_FAILURE, "pthread_join");
    REQUIRE(armed && stopped && w.arm_denied, CONTROL_FAILURE, "foreign-owner control");
    REQUIRE(pair_parity(w.inactive, w.rejected), SEMANTIC_FAILURE, "foreign forwarding");
    REQUIRE(check_counts("foreign owner", out, NULL, 0, 2), COVERAGE_FAILURE, "foreign refusal");
    return 0;
}

static int prove_nested(CfpSnapshot *out) {
    Pair inactive = probe_pair();
    REQUIRE(cfp_arm(), CONTROL_FAILURE, "arm simulated nested");
    int held = cfp_simulate_reentry(1);
    Pair rejected = probe_pair();
    int restored = cfp_simulate_reentry(0);
    int stopped = cfp_snapshot(out, 1);
    REQUIRE(held && restored && stopped, CONTROL_FAILURE, "simulated reentry control");
    REQUIRE(pair_parity(inactive, rejected), SEMANTIC_FAILURE, "nested forwarding");
    REQUIRE(check_counts("simulated nested", out, NULL, 2, 0), COVERAGE_FAILURE, "nested refusal");
    return 0;
}

int main(void) {
    if (!cfp_arm || !cfp_snapshot || !cfp_simulate_reentry) {
        fputs("Stage 2A missing inserted interposer controls\n", stderr);
        return CONTROL_FAILURE;
    }
    long page = sysconf(_SC_PAGESIZE);
    REQUIRE(page > 1, CONTROL_FAILURE, "page size");
    int inactive_errnos[ERRNO_COUNT], armed_errnos[ERRNO_COUNT];
    CfpSnapshot inactive, normal, simulated, foreign;
    int line = run_semantics((size_t)page, inactive_errnos);
    if (line) return report_failure(SEMANTIC_FAILURE, "inactive semantics", line);
    REQUIRE(cfp_snapshot(&inactive, 0), CONTROL_FAILURE, "inactive snapshot");
    REQUIRE(check_counts("inactive", &inactive, NULL, 0, 0), COVERAGE_FAILURE, "inactive passthrough");

    REQUIRE(cfp_arm(), CONTROL_FAILURE, "arm semantics");
    line = run_semantics((size_t)page, armed_errnos);
    REQUIRE(cfp_snapshot(&normal, 1), CONTROL_FAILURE, "stop semantics");
    if (line) return report_failure(SEMANTIC_FAILURE, "armed semantics", line);
    for (size_t i = 0; i < ERRNO_COUNT; ++i) {
        if (inactive_errnos[i] != armed_errnos[i]) {
            fprintf(stderr, "Stage 2A %s errno inactive=%d armed=%d\n",
                    errno_names[i], inactive_errnos[i], armed_errnos[i]);
            return SEMANTIC_FAILURE;
        }
    }
    static const uint64_t expected[CFP_SYMBOL_COUNT] = {
        [CFP_malloc] = 1, [CFP_calloc] = 1, [CFP_realloc] = 3, [CFP_free] = 5,
        [CFP_posix_memalign] = 2, [CFP_aligned_alloc] = 2, [CFP_mmap] = 2,
        [CFP_mprotect] = 2, [CFP_madvise] = 2, [CFP_munmap] = 2,
    };
    REQUIRE(check_counts("armed", &normal, expected, 0, 0), COVERAGE_FAILURE, "armed binding");

    int status = prove_nested(&simulated);
    if (status) return status;
    status = prove_foreign(&foreign);
    if (status) return status;

    fputs("{\"stage\":\"2A\",\"prearm\":\"zero\",\"armed\":{", stdout);
    for (size_t i = 0; i < CFP_SYMBOL_COUNT; ++i)
        printf("%s\"%s\":%" PRIu64, i ? "," : "", symbol_names[i], normal.calls[i]);
    printf("},\"armed_nested\":%" PRIu64 ",\"armed_foreign\":%" PRIu64,
           normal.nested, normal.foreign);
    printf(",\"simulated_nested_refused\":%" PRIu64 ",\"foreign_owner_refused\":%" PRIu64,
           simulated.nested, foreign.foreign);
    fputs(",\"semantic_errno_inactive_equals_armed\":{", stdout);
    for (size_t i = 0; i < ERRNO_COUNT; ++i)
        printf("%s\"%s\":%d", i ? "," : "", errno_names[i], armed_errnos[i]);
    puts("}}");
    return 0;
}
