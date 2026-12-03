/* AI-authored launcher-private tier. Only launchers that request auto JIT
 * include the backend. The shared VM has no machine-code writer or mapper. */
#ifndef BENDER_AUTO_JIT_H
#define BENDER_AUTO_JIT_H
#include <bender.h>
#if defined(__APPLE__) && defined(__aarch64__) && defined(__clang__) && \
    !defined(__arm64e__) && !defined(__SWITCH__) && !defined(__NX__) && \
    !defined(BENDER_NO_JIT) && !defined(BENDER_NO_FFI_JIT) && !defined(BENDER_BOOTSTRAP) && defined(BENDER_NANBOX_64)
#include <TargetConditionals.h>
#if TARGET_OS_OSX && !TARGET_OS_IPHONE && !TARGET_OS_MACCATALYST
#define BENDER_AUTO_JIT_MAC 1
#endif
#endif

#ifdef BENDER_AUTO_JIT_MAC
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/* Private static-runtime seam. Definitions and VM frames are borrowed only
 * for this synchronous invocation; no descriptor or pointer is published. */
BENDER_API void bender_auto_jit_bind(BenderBuildConfig, size_t, size_t,
                                     int (*entry)(BenderFuncDef *, Bender *));

enum { AJ_SITES = 8, AJ_OPS = 32, AJ_MIN_OPS = 8, AJ_HOT = 256 };
typedef void (*AJLeaf)(Bender *);
typedef struct {
    uint32_t words[AJ_OPS + 1];
    unsigned inputs, len, arity, slots, calls;
    AJLeaf run;
} AJPlan;
static AJPlan aj_plans[AJ_SITES];
static pthread_t aj_owner;
static int aj_reporting, aj_blocked;
static unsigned aj_published;
static uint64_t aj_entries, aj_misses;

/* Validate dataflow from numeric parameters. ARM D0..D7 are caller-saved;
 * X0 points to the current frame. Only fixed-offset in-frame loads/stores,
 * scalar arithmetic, and one return are encodable. No immediates, pointers,
 * C helpers, jumps, or polls are imported from bytecode. */
static int aj_translate(const uint32_t *w, unsigned n, unsigned arity, unsigned slots,
                        unsigned *inputs, uint32_t *out) {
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
    for (unsigned s = 0; dirty; ++s, dirty >>= 1) {
        if (dirty & 1u) out[pc++] = UINT32_C(0xfd000000) | (s << 10) | s;
    }
    out[pc++] = UINT32_C(0xd65f03c0);
    *inputs = used;
    return pc;
}

static AJLeaf aj_seal(const uint32_t *code, size_t bytes) {
    long page = sysconf(_SC_PAGESIZE);
    if (page <= 0 || bytes > (size_t)page) return NULL;
    void *p = mmap(NULL, (size_t)page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) return NULL;
    memcpy(p, code, bytes);
    __builtin___clear_cache((char *)p, (char *)p + bytes);
    if (mprotect(p, (size_t)page, PROT_READ | PROT_EXEC)) {
        munmap(p, (size_t)page);
        return NULL;
    }
    return (AJLeaf)p;
}

static int aj_enter(BenderFuncDef *d, Bender *slots) {
    if (d->bytecode_length <= AJ_MIN_OPS || d->bytecode_length > AJ_OPS + 1 ||
        (unsigned)d->slotcount > 8 || (unsigned)d->arity > (unsigned)d->slotcount ||
        d->min_arity != d->arity || d->max_arity != d->arity ||
        d->environments_length || d->defs_length || d->constants_length || d->named_args_count ||
        (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                     BENDER_FUNCDEF_FLAG_NAMEDARGS | BENDER_FUNCDEF_FLAG_STRUCTARG))) return 0;
    if (!pthread_equal(aj_owner, pthread_self()) || aj_blocked) return 0;
    const uint32_t *w = d->bytecode;
    unsigned n = (unsigned)d->bytecode_length - 1, arity = (unsigned)d->arity;
    if ((w[n] & 255u) != JOP_RETURN) return 0;
    uint32_t hash = w[0] * UINT32_C(2654435761) + w[n-1] * UINT32_C(2246822519) + n;
    AJPlan *p = aj_plans + (hash >> 29);
    uint32_t code[8 + AJ_OPS + 8 + 1];
    size_t size = (n + 1) * sizeof(*w);
    if (p->len != n || p->arity != arity || p->slots != (unsigned)d->slotcount ||
        memcmp(w, p->words, size)) {
        /* Never evict or make published code writable again. */
        unsigned inputs;
        if (p->run || !aj_translate(w, n, arity, d->slotcount, &inputs, code)) return 0;
        memcpy(p->words, w, size);
        p->len = n; p->arity = arity; p->slots = d->slotcount; p->inputs = inputs; p->calls = 0;
    }
    /* The plan's finite-intermediate proof assumes |input| <= 256. */
    for (unsigned bits = p->inputs, s = 0; bits; bits >>= 1, ++s) {
        if ((bits & 1u) && (slots[s].u64 & UINT64_C(0x7fffffffffffffff)) > UINT64_C(0x4070000000000000)) {
            if (aj_reporting) ++aj_misses;
            return 0;
        }
    }
    uint64_t fpcr;
    __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
    if (fpcr) return 0;
    if (!p->run) {
        if (++p->calls < AJ_HOT) return 0;
        unsigned inputs;
        int count = aj_translate(w, n, arity, p->slots, &inputs, code);
        if (!count || !(p->run = aj_seal(code, (size_t)count * sizeof(*code)))) {
            aj_blocked = 1; /* platform denial: interpret, no retries */
            return 0;
        }
        ++aj_published;
    }
    p->run(slots);
    if (aj_reporting) ++aj_entries;
    return (int)n; /* materialized frame; the original VM RETURN still runs */
}

static void aj_report(void) {
    if (!pthread_equal(aj_owner, pthread_self())) return;
    fprintf(stderr, "auto-jit: compiled=%u entries=%llu guard-misses=%llu denied=%d\n",
            aj_published, (unsigned long long)aj_entries, (unsigned long long)aj_misses, aj_blocked);
}

static void bender_auto_jit_start(void) {
    const char *mode = getenv("BENDER_JIT");
    if (mode && (!strcmp(mode, "0") || !strcmp(mode, "off"))) return;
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
