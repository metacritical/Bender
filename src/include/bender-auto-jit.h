/* AI-authored launcher-private tier. Only launchers that request auto JIT
 * include the backend. RW→RX sealing is shared with the FFI in the runtime. */
#ifndef BENDER_AUTO_JIT_H
#define BENDER_AUTO_JIT_H
#include <bender.h>
BENDER_API void bender_execmem_forbid(void);
#if defined(__APPLE__) && defined(__aarch64__) && defined(__clang__) && \
    !defined(__arm64e__) && !defined(__SWITCH__) && !defined(__NX__) && \
    defined(BENDER_FFI_JIT) && !defined(BENDER_BOOTSTRAP) && defined(BENDER_NANBOX_64)
#include <TargetConditionals.h>
#if TARGET_OS_OSX && !TARGET_OS_IPHONE && !TARGET_OS_MACCATALYST
#define BENDER_AUTO_JIT_MAC 1
#endif
#endif
#if (defined(BENDER_JIT_C_TINYCC) || defined(BENDER_JIT_C_CLANG) || defined(BENDER_JIT_REQUIRE_ARM64)) && !defined(BENDER_AUTO_JIT_MAC)
#error Explicit JIT backend requires an arm64 macOS JIT-enabled runtime
#endif

#ifdef BENDER_AUTO_JIT_MAC
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#if defined(BENDER_JIT_C_TINYCC) || defined(BENDER_JIT_C_CLANG)
#define AJ_USE_C 1
#include <bender-jit-c-leaf.h>
#endif
#if defined(BENDER_JIT_C_TINYCC)
#define AJ_BACKEND "tinycc"
#elif defined(BENDER_JIT_C_CLANG)
#define AJ_BACKEND "clang"
#else
#define AJ_BACKEND "arm64"
#endif

/* Private static-runtime seam. Definitions and VM frames are borrowed only
 * for this synchronous invocation; no descriptor or pointer is published. */
BENDER_API void bender_auto_jit_bind(BenderBuildConfig, size_t, size_t,
                                     int (*entry)(BenderFuncDef *, Bender *));
BENDER_API int bender_execmem_seal(void *, size_t);

enum { AJ_SITES = 8, AJ_OPS = 32, AJ_MIN_OPS = 8, AJ_HOT = 256, AJ_EARLY = 3 };
typedef void (*AJLeaf)(Bender *);
typedef struct {
    uint32_t words[AJ_OPS + 1];
    unsigned inputs, dirty, len, arity, slots, calls;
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
#ifndef AJ_USE_C
static unsigned aj_hot = AJ_HOT;
#else
enum { aj_hot = AJ_HOT };
#endif
static unsigned aj_published, aj_workers;
static uint64_t aj_entries, aj_misses, aj_worker_entries;
static uint64_t aj_compile_ns;
#define AJ_COUNT(x) (void)__atomic_fetch_add(&(x), 1, __ATOMIC_RELAXED)
#define AJ_READ(x) __atomic_load_n(&(x), __ATOMIC_RELAXED)

/* Validate dataflow from numeric parameters. ARM D0..D7 are caller-saved;
 * X0 points to the current frame. Only fixed-offset in-frame loads/stores,
 * scalar arithmetic, and one return are encodable. No immediates, pointers,
 * C helpers, jumps, or polls are imported from bytecode. */
static int aj_translate(const uint32_t *w, unsigned n, unsigned arity, unsigned slots,
                        unsigned *inputs, unsigned *writes, uint32_t *out) {
    unsigned live = 0, dirty = 0, used = 0;
    unsigned exp[8] = {8, 8, 8, 8, 8, 8, 8, 8};
    int pc = 0;
    for (unsigned k = 0; k < n; ++k) {
        uint32_t v = w[k], op;
        switch (v & 255u) {
            case JOP_ADD: case JOP_ADD_NUM: op = UINT32_C(0x1e602800); break;
            case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: op = UINT32_C(0x1e603800); break;
            case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: op = UINT32_C(0x1e600800); break;
            default: return 0;
        }
        unsigned a = (v >> 8) & 255u, b = (v >> 16) & 255u, c = v >> 24;
        if (a >= slots || b >= slots || c >= slots) return 0;
        /* |arg| <= 2^8 at entry. Prove all intermediate boxes stay finite,
         * including round-to-nearest at the representable power-of-two
         * bound. This admits long chains without speculative partial writes. */
        unsigned bound = op == UINT32_C(0x1e600800) ? exp[b] + exp[c] :
                         1 + (exp[b] > exp[c] ? exp[b] : exp[c]);
        if (bound > 1023) return 0;
        exp[a] = bound;
        unsigned need = ((1u << b) | (1u << c)) & ~live;
        if (need >> arity) return 0;
        used |= need;
        for (unsigned s = 0; need; ++s, need >>= 1) {
            if (need & 1u) out[pc++] = UINT32_C(0xfd400000) | (s << 10) | s;
        }
        out[pc++] = op | (c << 16) | (b << 5) | a;
        live |= (1u << a) | (1u << b) | (1u << c);
        dirty |= 1u << a;
    }
    if ((w[n] & 255u) != JOP_RETURN || (w[n] >> 8) >= slots ||
        !(live & (1u << (w[n] >> 8)))) return 0;
    if (writes) *writes = dirty;
    for (unsigned s = 0; dirty; ++s, dirty >>= 1) {
        if (dirty & 1u) out[pc++] = UINT32_C(0xfd000000) | (s << 10) | s;
    }
    out[pc++] = UINT32_C(0xd65f03c0);
    *inputs = used;
    return pc;
}

#ifndef AJ_USE_C
static AJLeaf aj_seal(const uint32_t *code, size_t bytes) {
    long page = sysconf(_SC_PAGESIZE);
    if (page <= 0 || bytes > (size_t)page) return NULL;
    void *p = mmap(NULL, (size_t)page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) return NULL;
    memcpy(p, code, bytes);
    if (!bender_execmem_seal(p, (size_t)page)) {
        munmap(p, (size_t)page);
        return NULL;
    }
    return (AJLeaf)p;
}
#endif

static int aj_matches(const AJPlan *plan, const uint32_t *words, unsigned n,
                      unsigned arity, unsigned slots, size_t size) {
    return plan->len == n && plan->arity == arity && plan->slots == slots &&
           !memcmp(words, plan->words, size);
}

static int aj_enter(BenderFuncDef *d, Bender *slots) {
    if (d->bytecode_length <= AJ_MIN_OPS || d->bytecode_length > AJ_OPS + 1 ||
        (unsigned)d->slotcount > 8 || (unsigned)d->arity > (unsigned)d->slotcount ||
        d->min_arity != d->arity || d->max_arity != d->arity ||
        d->environments_length || d->defs_length || d->constants_length || d->named_args_count ||
        (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                     BENDER_FUNCDEF_FLAG_NAMEDARGS | BENDER_FUNCDEF_FLAG_STRUCTARG))) return 0;
    const uint32_t *w = d->bytecode;
    unsigned n = (unsigned)d->bytecode_length - 1, arity = (unsigned)d->arity;
    if ((w[n] & 255u) != JOP_RETURN) return 0;
    uint32_t hash = w[0] * UINT32_C(2654435761) + w[n-1] * UINT32_C(2246822519) + n;
    unsigned id = hash >> 29;
    unsigned phase = __atomic_load_n(&aj_phase[id], __ATOMIC_ACQUIRE);
    if (phase != AJ_READY && (phase != AJ_EMPTY || AJ_READ(aj_blocked))) return 0;
    AJPlan *p = phase == AJ_READY ? aj_plans + id : aj_warm + id;
    uint32_t code[8 + AJ_OPS + 8 + 1];
    size_t size = (n + 1) * sizeof(*w);
    int matches = aj_matches(p, w, n, arity, d->slotcount, size);
#ifndef AJ_USE_C
    if (!matches && phase == AJ_READY && aj_hot == AJ_EARLY) {
        /* The hash picks a starting slot, not an identity. Keep old pages
         * immutable and try the next slot for structurally different code. */
        for (unsigned probe = 1; probe < AJ_SITES; ++probe) {
            id = (id + 1) % AJ_SITES;
            phase = __atomic_load_n(&aj_phase[id], __ATOMIC_ACQUIRE);
            if (phase != AJ_READY && (phase != AJ_EMPTY || AJ_READ(aj_blocked))) return 0;
            p = phase == AJ_READY ? aj_plans + id : aj_warm + id;
            matches = aj_matches(p, w, n, arity, d->slotcount, size);
            if (matches || phase == AJ_EMPTY) break;
        }
    }
#endif
    if (!matches) {
        unsigned inputs, writes;
        if (p->run || !aj_translate(w, n, arity, d->slotcount, &inputs, &writes, code)) return 0;
        memcpy(p->words, w, size);
        p->len = n; p->arity = arity; p->slots = d->slotcount;
        p->inputs = inputs; p->dirty = writes; p->calls = 0;
    }
    /* The plan's finite-intermediate proof assumes |input| <= 256. */
    for (unsigned bits = p->inputs, s = 0; bits; bits >>= 1, ++s) {
        if ((bits & 1u) && (slots[s].u64 & UINT64_C(0x7fffffffffffffff)) > UINT64_C(0x4070000000000000)) {
            if (aj_reporting) AJ_COUNT(aj_misses);
            return 0;
        }
    }
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    if (fpcr) return 0;
    if (!p->run) {
        if (++p->calls < aj_hot) return 0;
        unsigned empty = AJ_EMPTY;
        if (!__atomic_compare_exchange_n(&aj_phase[id], &empty, AJ_BUILDING, 0,
                                         __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) return 0;
        uint64_t start = aj_reporting ? clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) : 0;
#ifdef AJ_USE_C
        char source[2048];
        AJCLeaf codeptr = aj_c_source(source, sizeof source, p->words, n, p->inputs, p->dirty)
            ? aj_c_compile(source, &p->backend_owner) : NULL;
#else
        unsigned inputs;
        int count = aj_translate(p->words, n, arity, p->slots, &inputs, NULL, code);
        AJLeaf codeptr = count ? aj_seal(code, (size_t)count * sizeof(*code)) : NULL;
#endif
        if (aj_reporting)
            __atomic_fetch_add(&aj_compile_ns, clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) - start, __ATOMIC_RELAXED);
        if (!codeptr) {
            __atomic_store_n(&aj_blocked, 1, __ATOMIC_RELAXED);
            __atomic_store_n(&aj_phase[id], AJ_REFUSED, __ATOMIC_RELEASE);
            return 0;
        }
        aj_plans[id] = *p;
        p = aj_plans + id;
        p->run = codeptr;
        AJ_COUNT(aj_published);
        __atomic_store_n(&aj_phase[id], AJ_READY, __ATOMIC_RELEASE);
    }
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
        AJ_COUNT(aj_entries);
        if (!pthread_equal(aj_owner, pthread_self())) {
            AJ_COUNT(aj_worker_entries);
            if (!aj_counted_worker) { aj_counted_worker = 1; AJ_COUNT(aj_workers); }
        }
    }
    return (int)n; /* materialized frame; the original VM RETURN still runs */
}

static void aj_report(void) {
    fprintf(stderr, "auto-jit: compiled=%u entries=%llu guard-misses=%llu denied=%d workers=%u worker-entries=%llu backend=%s compile-ns=%llu\n",
            AJ_READ(aj_published), (unsigned long long)AJ_READ(aj_entries), (unsigned long long)AJ_READ(aj_misses),
            AJ_READ(aj_blocked), AJ_READ(aj_workers), (unsigned long long)AJ_READ(aj_worker_entries),
            AJ_BACKEND, (unsigned long long)AJ_READ(aj_compile_ns));
}

static void bender_auto_jit_start(void) {
    const char *mode = getenv("BENDER_JIT");
    if (mode && (!strcmp(mode, "0") || !strcmp(mode, "off"))) return;
#ifndef AJ_USE_C
    const char *early = getenv("BENDER_JIT_EARLY");
    if (early && !strcmp(early, "1")) aj_hot = AJ_EARLY;
#endif
    aj_owner = pthread_self();
    const char *report = getenv("BENDER_JIT_REPORT");
    if (report && !strcmp(report, "1")) { aj_reporting = 1; atexit(aj_report); }
    bender_auto_jit_bind(bender_config_current(), sizeof(BenderFuncDef),
                         offsetof(BenderFuncDef, bytecode), aj_enter);
}
#else
#define bender_auto_jit_start() ((void)0)
#endif
#endif
