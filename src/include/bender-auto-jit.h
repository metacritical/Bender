/* AI-authored launcher-private tier. Only launchers that request auto JIT
 * include the backend. RW→RX sealing is shared with the FFI in the runtime. */
#ifndef BENDER_AUTO_JIT_H
#define BENDER_AUTO_JIT_H
#include <bender.h>
BENDER_API void bender_execmem_forbid(void);
#if defined(__APPLE__) && defined(BENDER_DIRECT_ARM64) && defined(__clang__)
#define BENDER_AUTO_JIT_MAC 1
#endif
#if (defined(BENDER_JIT_C_TINYCC) || defined(BENDER_JIT_C_CLANG)) && !defined(BENDER_AUTO_JIT_MAC)
#error C JIT backend requires an arm64 macOS JIT-enabled runtime
#endif
#if (defined(BENDER_JIT_REQUIRE_ARM64) && !defined(BENDER_DIRECT_ARM64)) || \
    (defined(BENDER_JIT_REQUIRE_X64) && !defined(BENDER_DIRECT_X64)) || \
    (defined(BENDER_JIT_REQUIRE_X86) && !defined(BENDER_DIRECT_X86))
#error Explicit direct JIT backend does not match the target ABI or JIT policy
#endif
#if defined(BENDER_JIT_REQUIRE_ARM64) || defined(BENDER_JIT_REQUIRE_X64) || defined(BENDER_JIT_REQUIRE_X86)
#define AJ_REQUIRE_DIRECT 1
#endif

#ifdef BENDER_DIRECT_JIT
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>

#if defined(BENDER_JIT_C_TINYCC) || defined(BENDER_JIT_C_CLANG)
#define AJ_USE_C 1
#include <bender-jit-c-leaf.h>
#endif
#if defined(BENDER_JIT_C_TINYCC)
#define AJ_BACKEND "tinycc"
#elif defined(BENDER_JIT_C_CLANG)
#define AJ_BACKEND "clang"
#elif defined(BENDER_DIRECT_X64)
#define AJ_BACKEND "x86_64"
#elif defined(BENDER_DIRECT_X86)
#define AJ_BACKEND "x86"
#else
#define AJ_BACKEND "arm64"
#endif

/* Private static-runtime seam. Definitions and VM frames are borrowed only
 * for this synchronous invocation; no descriptor or pointer is published. */
#ifdef AJ_REQUIRE_DIRECT
BENDER_API int bender_auto_jit_bind_direct(BenderBuildConfig, size_t, size_t,
                                          int (*entry)(BenderFuncDef *, Bender *));
#else
BENDER_API void bender_auto_jit_bind(BenderBuildConfig, size_t, size_t,
                                     int (*entry)(BenderFuncDef *, Bender *));
#endif
BENDER_API int bender_execmem_seal(void *, size_t);

enum { AJ_SITES = 8, AJ_OPS = 32, AJ_MIN_OPS = 8, AJ_HOT = 256, AJ_EARLY = 3 };
#if defined(BENDER_SHARED_DEV_KEY) && !defined(BENDER_NO_PGO) && !defined(AJ_USE_C)
#define AJ_SHARED_PROFILE 1
#endif
typedef void (*AJLeaf)(Bender *);
typedef struct {
    uint32_t words[AJ_OPS + 1];
    unsigned inputs, dirty, len, arity, slots, calls, loop;
#ifdef AJ_SHARED_PROFILE
    unsigned shared_record; /* one-based index into immutable launcher data */
#endif
#ifdef AJ_USE_C
    AJCLeaf run;
    void *backend_owner;
#else
    AJLeaf run;
#endif
} AJPlan;
static AJPlan aj_plans[AJ_SITES];
/* A publisher claims an empty slot, fills immutable words/code, then
 * release-publishes it. Contenders never wait or access a partial plan.
 * Cold counters are thread-local and hold no pointers into a VM. */
enum { AJ_EMPTY, AJ_BUILDING, AJ_READY, AJ_REFUSED };
static unsigned aj_phase[AJ_SITES];
static __thread AJPlan aj_warm[AJ_SITES];
static __thread int aj_counted_worker;
static pthread_t aj_owner;
static int aj_reporting, aj_blocked;
#if defined(BENDER_AUTO_JIT_MAC) && !defined(AJ_USE_C)
static int aj_early;
#else
enum { aj_early = 0 };
#endif
static unsigned aj_published, aj_workers;
static uint64_t aj_entries, aj_misses, aj_worker_entries;
static uint64_t aj_compile_ns;
#define AJ_COUNT(x) (void)__atomic_fetch_add(&(x), 1, __ATOMIC_RELAXED)
#define AJ_READ(x) __atomic_load_n(&(x), __ATOMIC_RELAXED)

#include <bender-jit-feedback.h>
#include <bender-jit-direct.h>
#if !defined(AJ_USE_C) && (defined(BENDER_DIRECT_ARM64) || defined(BENDER_DIRECT_X64))
#define AJ_LINEAR_SCAN 1
enum { AJ_SLOTS = 32 };
#include <bender-jit-scan.h>
#else
enum { AJ_SLOTS = 8 };
#endif

static int aj_decode_math(uint32_t word, unsigned *op, int *immediate) {
    *immediate = 0;
    switch (word & 255u) {
        case JOP_ADD: case JOP_ADD_NUM: *op = AJ_ADD; return 1;
        case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: *op = AJ_SUB; return 1;
        case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: *op = AJ_MUL; return 1;
#ifndef AJ_USE_C
        case JOP_ADD_IMMEDIATE: *op = AJ_ADD; break;
        case JOP_SUBTRACT_IMMEDIATE: *op = AJ_SUB; break;
        case JOP_MULTIPLY_IMMEDIATE: *op = AJ_MUL; break;
#endif
        default: return 0;
    }
    *immediate = 1;
    return 1;
}

#ifdef AJ_SHARED_PROFILE
#include <bender-jit-shared-profile.h>
#endif

/* Validate dataflow from numeric parameters. Only fixed-offset in-frame
 * loads/stores, signed byte constants, scalar arithmetic and return. */
static int aj_encode(const uint32_t *w, unsigned n, unsigned arity, unsigned slots,
                     unsigned *inputs, unsigned *writes, uint32_t *out, unsigned loop) {
    unsigned live = 0, dirty = 0, used = 0;
    unsigned exp[AJ_SLOTS];
    if (!n || n > AJ_OPS || slots > AJ_SLOTS || arity > slots) return 0;
    for (unsigned i = 0; i < slots; ++i) exp[i] = loop ? 32 : 8;
#ifdef AJ_LINEAR_SCAN
    AJScan scan = {0};
#else
    AJEmitter emit = aj_begin(out);
#endif
    for (unsigned k = 0; k < n; ++k) {
        uint32_t v = w[k];
        unsigned op;
        int immediate;
        if (!aj_decode_math(v, &op, &immediate)) return 0;
        unsigned a = (v >> 8) & 255u, b = (v >> 16) & 255u, c = v >> 24;
        if (a >= slots || b >= slots || (!immediate && c >= slots)) return 0;
        /* |arg| <= 2^8 at leaf entry, 2^32 for a loop. Bound intermediates,
         * including round-to-nearest at the representable power-of-two
         * bound. This admits long chains without speculative partial writes. */
        unsigned rhs = immediate ? 7 : exp[c];
        unsigned bound = op == AJ_MUL ? exp[b] + rhs :
                         1 + (exp[b] > rhs ? exp[b] : rhs);
        if (bound > 1023) return 0;
        exp[a] = bound;
        unsigned need = ((1u << b) | (immediate ? 0u : (1u << c))) & ~live;
        if (arity < 32 && (need >> arity)) return 0;
        used |= need;
#ifdef AJ_LINEAR_SCAN
        aj_record(&scan, k, op, a, b, c, immediate);
#else
        for (unsigned s = 0; need; ++s, need >>= 1) {
            if (need & 1u) aj_slot(&emit, s, 0);
        }
        aj_math(&emit, op, a, b, c, immediate);
#endif
        live |= (1u << a) | used;
        dirty |= 1u << a;
    }
    if (!loop && ((w[n] & 255u) != JOP_RETURN || (w[n] >> 8) >= slots ||
                  !(live & (1u << (w[n] >> 8))))) return 0;
    if (writes) *writes = dirty;
    *inputs = used;
#ifdef AJ_LINEAR_SCAN
    aj_allocate(&scan, dirty, n, AJ_REGS);
    return aj_rewrite(&scan, dirty, n, out);
#else
    for (unsigned s = 0; dirty; ++s, dirty >>= 1) {
        if (dirty & 1u) aj_slot(&emit, s, 1);
    }
    return aj_finish(&emit, out);
#endif
}

#ifndef AJ_USE_C
static void *aj_seal(const uint32_t *code, size_t bytes) {
    long page = sysconf(_SC_PAGESIZE);
    if (page <= 0 || bytes > (size_t)page) return NULL;
#if defined(MAP_ANON)
    void *p = mmap(NULL, (size_t)page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
#else
    int fd = open("/dev/zero", O_RDWR);
    if (fd < 0) return NULL;
    void *p = mmap(NULL, (size_t)page, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    close(fd);
#endif
    if (p == MAP_FAILED) return NULL;
    memcpy(p, code, bytes);
    if (!bender_execmem_seal(p, (size_t)page)) {
        munmap(p, (size_t)page);
        return NULL;
    }
    return p;
}
#endif

static inline int aj_guard(unsigned bits, Bender *slots, unsigned loop) {
    const uint64_t limit = loop ? UINT64_C(0x41f0000000000000) : UINT64_C(0x4070000000000000);
    for (; bits; bits &= bits - 1) {
        unsigned s = (unsigned)__builtin_ctz(bits);
#ifdef BENDER_DIRECT_X86
        if (!aj_x86_input_ok(slots[s].u64, limit)) {
#else
        if ((slots[s].u64 & UINT64_C(0x7fffffffffffffff)) > limit) {
#endif
            if (aj_reporting) AJ_COUNT(aj_misses);
            return 0;
        }
    }
    return aj_fp_default();
}

static void aj_note_entry(void) {
    AJ_COUNT(aj_entries);
    if (!pthread_equal(aj_owner, pthread_self())) {
        AJ_COUNT(aj_worker_entries);
        if (!aj_counted_worker) { aj_counted_worker = 1; AJ_COUNT(aj_workers); }
    }
}

/* Only a cold plan needs encoder storage or thread-local warmup state. */
static __attribute__((noinline)) int aj_prepare(const uint32_t *w, unsigned n, unsigned arity,
                                                unsigned count_slots, Bender *slots, const BenderFuncDef *leaf,
                                                unsigned id) {
    unsigned loop = leaf == NULL;
    unsigned phase = __atomic_load_n(&aj_phase[id], __ATOMIC_ACQUIRE);
    if (phase != AJ_EMPTY || AJ_READ(aj_blocked)) return 0;
    AJPlan *p = aj_warm + id;
    uint32_t code[AJ_CODE_WORDS];
    size_t size = (n + 1) * sizeof(*w);
    if (p->len != n || p->arity != arity || p->slots != count_slots || p->loop != loop ||
        memcmp(w, p->words, size)) {
        /* Never evict or make published code writable again. */
        unsigned inputs, writes;
        if (p->run || !aj_encode(w, n, arity, count_slots, &inputs, &writes, code, loop)) return 0;
        memcpy(p->words, w, size);
        p->len = n; p->arity = arity; p->slots = count_slots; p->loop = loop;
        p->inputs = inputs; p->dirty = writes; p->calls = 0;
    }
    if (!aj_guard(p->inputs, slots, loop)) return 0;
    {
        unsigned hot = aj_early && !loop ? AJ_EARLY : AJ_HOT;
        int warmed = aj_hot(++p->calls, hot, loop, count_slots, arity, n, w);
#ifdef AJ_SHARED_PROFILE
        /* Only a live validated leaf can borrow a historical warmup.
         * AI-authored by OpenAI GPT-6.2 Astra. */
        unsigned record = !warmed && leaf ? aj_shared_match(leaf, slots) : 0;
        if (!warmed && !record) return 0;
#else
        if (!warmed) return 0;
#endif
        unsigned empty = AJ_EMPTY;
        if (!__atomic_compare_exchange_n(&aj_phase[id], &empty, AJ_BUILDING, 0,
                                         __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return 0;
        uint64_t start = aj_reporting ? aj_now() : 0;
#ifdef AJ_USE_C
        char source[2048];
        AJCLeaf codeptr = aj_c_source(source, sizeof source, p->words, n, p->inputs, p->dirty)
            ? aj_c_compile(source, &p->backend_owner) : NULL;
#else
        unsigned inputs;
        int count = aj_encode(p->words, n, arity, p->slots, &inputs, NULL, code, loop);
        AJLeaf codeptr = count ? (AJLeaf)aj_seal(code, (size_t)count * sizeof(*code)) : NULL;
#endif
        if (aj_reporting)
            __atomic_fetch_add(&aj_compile_ns, aj_now() - start, __ATOMIC_RELAXED);
        if (!codeptr) {
            __atomic_store_n(&aj_blocked, 1, __ATOMIC_RELAXED);
            __atomic_store_n(&aj_phase[id], AJ_REFUSED, __ATOMIC_RELEASE);
            return 0;
        }
        aj_plans[id] = *p;
        p = aj_plans + id;
        p->run = codeptr;
#ifdef AJ_SHARED_PROFILE
        p->shared_record = record;
        if (record && aj_reporting) AJ_COUNT(aj_shared_matches);
#endif
        AJ_COUNT(aj_published);
        __atomic_store_n(&aj_phase[id], AJ_READY, __ATOMIC_RELEASE);
    }
    return 1;
}

static inline int aj_execute(AJPlan *p, Bender *slots) {
#ifdef AJ_USE_C
    /* Use actual double objects in generated C, not a type-punned VM
     * frame. No pointer, cell or object from the VM crosses this ABI. */
    double numeric[8];
    for (unsigned b = p->inputs; b; b &= b - 1) {
        unsigned i = __builtin_ctz(b);
        numeric[i] = slots[i].number;
    }
    p->run(numeric);
    for (unsigned b = p->dirty; b; b &= b - 1) {
        unsigned i = __builtin_ctz(b);
        slots[i].number = numeric[i];
    }
#else
    p->run(slots);
#endif
    if (aj_reporting) {
        aj_note_entry();
#ifdef AJ_SHARED_PROFILE
        if (p->shared_record) AJ_COUNT(aj_shared_entries);
        else aj_record_seeded(p->calls);
#else
        aj_record_seeded(p->calls);
#endif
    }
    return (int)p->len; /* materialized frame, resume at first unexecuted PC */
}

static int aj_enter(BenderFuncDef *d, Bender *slots) {
    if (d->bytecode_length <= AJ_MIN_OPS || d->bytecode_length > AJ_OPS + 1 ||
        (unsigned)d->slotcount > AJ_SLOTS || (unsigned)d->arity > (unsigned)d->slotcount ||
        d->min_arity != d->arity || d->max_arity != d->arity ||
        d->environments_length || d->defs_length || d->constants_length || d->named_args_count ||
        (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                     BENDER_FUNCDEF_FLAG_NAMEDARGS | BENDER_FUNCDEF_FLAG_STRUCTARG))) return 0;
    unsigned n = (unsigned)d->bytecode_length - 1;
    if ((d->bytecode[n] & 255u) != JOP_RETURN) return 0;
    const uint32_t *w = d->bytecode;
    unsigned id = (w[0] * UINT32_C(2654435761) + w[n-1] * UINT32_C(2246822519) + n) >> 29;
    unsigned probes = aj_early ? AJ_SITES : 1;
    for (unsigned probe = 0; probe < probes; ++probe, id = (id + 1) % AJ_SITES) {
        AJPlan *p = aj_plans + id;
        if (__atomic_load_n(&aj_phase[id], __ATOMIC_ACQUIRE) != AJ_READY) {
            if (!aj_prepare(w, n, d->arity, d->slotcount, slots, d, id)) return 0;
        }
        /* The hash picks a starting slot, not an identity. The opt-in
         * policy can try another slot without replacing a published plan. */
        int match = !p->loop && p->len == n && p->arity == (unsigned)d->arity &&
                    p->slots == (unsigned)d->slotcount && !memcmp(w, p->words, (n + 1) * sizeof(*w));
#ifdef AJ_SHARED_PROFILE
        if (match && p->shared_record)
            match = aj_shared_identity(aj_shared_records + p->shared_record - 1, d);
        /* Other collisions retain the existing admission policy. */
        if (!match && probes == 1 && (p->shared_record || aj_shared_match(d, slots))) probes = AJ_SITES;
#endif
        if (!match) continue;
        if (!aj_guard(p->inputs, slots, 0)) return 0;
#ifdef AJ_SHARED_PROFILE
        if (p->shared_record && !aj_shared_numeric(slots, p->arity)) return 0;
#endif
        return aj_execute(p, slots);
    }
    return 0;
}

#if defined(BENDER_JIT_LOOP_PROBE) && !defined(AJ_USE_C)
#include <bender-jit-loop.h>
#endif

static void aj_report(void) {
    fprintf(stderr, "auto-jit: compiled=%u entries=%llu guard-misses=%llu denied=%d workers=%u worker-entries=%llu backend=%s compile-ns=%llu\n",
            AJ_READ(aj_published), (unsigned long long)AJ_READ(aj_entries), (unsigned long long)AJ_READ(aj_misses),
            AJ_READ(aj_blocked), AJ_READ(aj_workers), (unsigned long long)AJ_READ(aj_worker_entries),
            AJ_BACKEND, (unsigned long long)AJ_READ(aj_compile_ns));
#ifdef AJ_SHARED_PROFILE
    aj_shared_report();
#endif
}

static void bender_auto_jit_start(void) {
    const char *mode = getenv("BENDER_JIT");
    if (mode && (!strcmp(mode, "0") || !strcmp(mode, "off"))) return;
#if defined(BENDER_AUTO_JIT_MAC) && !defined(AJ_USE_C)
    const char *early = getenv("BENDER_JIT_EARLY");
    aj_early = early && !strcmp(early, "1");
#endif
    aj_owner = pthread_self();
    const char *report = getenv("BENDER_JIT_REPORT");
    int report_enabled = report && !strcmp(report, "1");
    if (report_enabled) aj_reporting = 1;
    aj_feedback_start();
#ifdef AJ_SHARED_PROFILE
    pthread_once(&aj_shared_once, aj_shared_start);
#endif
#ifdef AJ_REQUIRE_DIRECT
    if (!bender_auto_jit_bind_direct(bender_config_current(), sizeof(BenderFuncDef),
                                    offsetof(BenderFuncDef, bytecode), aj_enter)) {
        fprintf(stderr, "Explicit direct JIT backend %s rejected by the linked runtime\n", AJ_BACKEND);
        exit(EXIT_FAILURE);
    }
#else
    bender_auto_jit_bind(bender_config_current(), sizeof(BenderFuncDef),
                         offsetof(BenderFuncDef, bytecode), aj_enter);
#endif
    if (report_enabled) atexit(aj_report);
#if defined(BENDER_JIT_LOOP_PROBE) && !defined(AJ_USE_C)
    const char *loops = getenv("BENDER_JIT_LOOPS");
    int all_loops = loops && !strcmp(loops, "1");
    int (*loop)(const uint32_t *, unsigned, unsigned, Bender *) = all_loops ? aj_loop : NULL;
#ifdef BENDER_AUTO_JIT_MAC
    const char *vector_update = getenv("BENDER_JIT_VECTOR_UPDATE");
    const char *array_copy = getenv("BENDER_JIT_ARRAY_COPY");
    aj_vector_update_enabled = vector_update && !strcmp(vector_update, "1");
    aj_array_copy_enabled = all_loops && array_copy && !strcmp(array_copy, "1");
    if (aj_vector_update_enabled && !all_loops) loop = aj_vector_update_loop;
    if (all_loops) {
        const char *indexed = getenv("BENDER_JIT_INDEXED");
        aj_indexed_enabled = indexed && !strcmp(indexed, "1");
#ifdef BENDER_JIT_IMAGE
        const char *capture_bound = getenv("BENDER_JIT_CAPTURE_BOUND");
        aj_capture_bound_enabled = capture_bound && !strcmp(capture_bound, "1");
#endif
    }
#endif
    if (loop) {
        if (aj_reporting) atexit(aj_loop_report);
        bender_auto_jit_bind_loop(aj_enter, loop);
#ifdef BENDER_AUTO_JIT_MAC
        if (aj_indexed_enabled) bender_auto_jit_enable_indexed(aj_enter);
        if (aj_array_copy_enabled) {
            bender_auto_jit_enable_array_copy(aj_enter);
            const char *linked = getenv("BENDER_JIT_LINKED_COPY");
            if (!linked || !strcmp(linked, "1")) bender_auto_jit_bind_copy(aj_enter, aj_linked_copy);
        }
        if (aj_vector_update_enabled) bender_auto_jit_enable_vector_update(aj_enter);
        if (aj_capture_bound_enabled) bender_auto_jit_enable_capture_bound(aj_enter);
#endif
    }
#endif
}
#else
#define bender_auto_jit_start() ((void)0)
#endif
#endif
