/* AI-authored allocator-request observer, compiled only as a test dylib. */
#define CFA_OBSERVER_BUILD
#include "compact-footprint-alloc-ledger-model.h"

#include <errno.h>
#include <mach/vm_prot.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* Only active and faults are shared; main alone accesses everything else.
 * Zero-initialized inactive before dyld insertion/constructors. */
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "need always-lock-free int atomics");
static struct {
    CLT table;
    atomic_uint active, faults;
    uintptr_t text_start, text_end;
    size_t null_frees;
    bool used, forwarding;
} observer;

/* This linked arm64 test supplies its trusted _mh_execute_header and a code
 * anchor in that same image. No dependence on dyld image enumeration order.
 * Translate file-backed __TEXT by its header-relative VM offset, equivalent
 * to applying the slide but without constructing a signed slide value. */
static bool cache_text(const struct mach_header_64 *h, uintptr_t code_anchor) {
    if (!h || !code_anchor || h->magic != MH_MAGIC_64 || h->filetype != MH_EXECUTE) return false;
    const uintptr_t base = (uintptr_t)h;
    if (sizeof *h > UINTPTR_MAX - base || h->sizeofcmds > UINTPTR_MAX - base - sizeof *h)
        return false;
    const size_t headers = sizeof *h + (size_t)h->sizeofcmds;
    const unsigned char *cursor = (const unsigned char *)(h + 1);
    size_t remaining = h->sizeofcmds;
    uintptr_t lo = 0, hi = 0;
    bool mapped = false;
    for (uint32_t i = 0; i < h->ncmds; ++i) {
        if (remaining < sizeof(struct load_command)) return false;
        const struct load_command *lc = (const struct load_command *)cursor;
        if (lc->cmdsize < sizeof *lc || lc->cmdsize > remaining || lc->cmdsize % 8) return false;
        if (lc->cmd == LC_SEGMENT_64) {
            if (lc->cmdsize < sizeof(struct segment_command_64)) return false;
            const struct segment_command_64 *seg = (const struct segment_command_64 *)lc;
            size_t section_bytes = lc->cmdsize - sizeof *seg;
            if (seg->nsects > section_bytes / sizeof(struct section_64)) return false;
            if (!strncmp(seg->segname, "__TEXT", sizeof seg->segname)) {
                if (mapped || seg->fileoff || seg->filesize < headers || seg->filesize > seg->vmsize ||
                        seg->vmsize > UINT64_MAX - seg->vmaddr || seg->vmsize > UINTPTR_MAX - base ||
                        !(seg->initprot & VM_PROT_EXECUTE)) return false;
                mapped = true;
                const struct section_64 *sec = (const struct section_64 *)(seg + 1);
                for (uint32_t j = 0; j < seg->nsects; ++j, ++sec) {
                    if (strncmp(sec->sectname, "__text", sizeof sec->sectname)) continue;
                    if (lo || strncmp(sec->segname, "__TEXT", sizeof sec->segname) ||
                            !(sec->flags & S_ATTR_PURE_INSTRUCTIONS) || !sec->size ||
                            (sec->flags & SECTION_TYPE) != S_REGULAR || sec->addr < seg->vmaddr ||
                            sec->size > seg->filesize) return false;
                    uint64_t delta = sec->addr - seg->vmaddr;
                    if (delta < headers || delta != sec->offset || delta > seg->filesize - sec->size)
                        return false;
                    lo = base + (uintptr_t)delta;
                    hi = lo + (uintptr_t)sec->size;
                }
            }
        }
        remaining -= lc->cmdsize;
        cursor += lc->cmdsize;
    }
    if (remaining || !mapped || !lo || code_anchor < lo || code_anchor >= hi) return false;
    observer.text_start = lo;
    observer.text_end = hi;
    return true;
}

int cfa_arm_v2(const struct mach_header_64 *header, uintptr_t code_anchor) {
    if (!pthread_main_np() || observer.used || observer.forwarding || !cache_text(header, code_anchor)) return 0;
    /* Touch existing libc errno and the owner predicate before publishing. */
    int *slot = __error();
    if (!slot) return 0;
    observer.used = true;
    atomic_store_explicit(&observer.active, 1, memory_order_release);
    return 1;
}

static bool owner_boundary(void) {
    return pthread_main_np() && !observer.forwarding &&
           atomic_load_explicit(&observer.active, memory_order_acquire);
}

static unsigned faults(void) {
    return atomic_load_explicit(&observer.faults, memory_order_acquire);
}

static void invalidate(unsigned reason) {
    if (reason) atomic_fetch_or_explicit(&observer.faults, reason, memory_order_release);
}

unsigned cfa_sample(CFASnapshot *out, int stop) {
    if (!out || (stop != 0 && stop != 1) || !owner_boundary()) return CFA_CONTROL;
    if (stop) atomic_store_explicit(&observer.active, 0, memory_order_release);
    unsigned bad = faults();
    if (bad) return bad;
    const CLT *t = &observer.table;
    *out = (CFASnapshot){.current = t->current, .peak = t->peak,
        .phase_peak = t->phase_peak[t->phase], .live = t->live,
        .successes = t->allocations, .retires = t->retires, .null_frees = observer.null_frees,
        .table_bss = sizeof *t, .other_observer_bss = sizeof observer - sizeof *t,
        .phase = t->phase};
    return 0;
}

unsigned cfa_phase(void) {
    if (!owner_boundary()) return CFA_CONTROL;
    unsigned bad = faults();
    if (bad) return bad;
    if (clt_next_phase(&observer.table)) return 0;
    invalidate(CFA_TABLE);
    return faults();
}

typedef struct { int *errno_slot; bool owns_guard, track; } Hook;

/* Keep the guard access behind an owner-only, side-effecting call: Clang
 * otherwise hoists the plain guard load into the foreign path at -O2. */
__attribute__((noinline)) static unsigned claim_owner(void) {
    unsigned refusal = cfa_admit_owner(true, observer.forwarding);
    if (!refusal) observer.forwarding = true;
    return refusal;
}

static Hook enter(uintptr_t pc, CFASymbol symbol, uintptr_t old_key) {
    if (!atomic_load_explicit(&observer.active, memory_order_acquire)) return (Hook){0};
    int *slot = __error(); /* Already-live libc errno; no observer TLS. */
    int incoming = *slot;
    unsigned refusal = pthread_main_np() ? claim_owner() : CFA_FOREIGN;
    Hook h = {.errno_slot = slot, .owns_guard = !refusal};
    if (h.owns_guard) {
        if (!faults()) {
            bool target = pc >= observer.text_start && pc < observer.text_end;
            refusal = cfa_admit_call(&observer.table, target, symbol, old_key);
            h.track = target && !refusal;
        }
    }
    invalidate(refusal);
    *slot = incoming; /* Last errno access before the direct original. */
    return h;
}

static void leave(Hook h, CFASymbol symbol, uintptr_t key, size_t count, size_t unit) {
    if (!h.errno_slot) return;
    const int outgoing = *h.errno_slot;
    if (h.owns_guard) {
        if (h.track && !faults()) {
            unsigned bad = symbol == CFA_calloc ? cfa_observe_calloc(&observer.table, key, count, unit)
                : cfa_observe_free(&observer.table, &observer.null_frees, key);
            invalidate(bad);
        }
        observer.forwarding = false;
    }
    *h.errno_slot = outgoing;
}

/* Capture LR at each replacement's actual entry, never in enter(). Each
 * same-public-name reference resolves from THIS image, not from the main. */
#define CALLER_PC ((uintptr_t)__builtin_extract_return_addr(__builtin_return_address(0)))
#define CFA_INTERPOSE(name) \
    __attribute__((used, section("__DATA,__interpose"))) \
    static const struct { __typeof__(&name) replacement, original; } \
    cfa_pair_##name = {cfa_hook_##name, name}

#define PASS_THROUGH(result, name, params, args, key) \
    __attribute__((noinline)) static result cfa_hook_##name params { \
        const uintptr_t pc = CALLER_PC; \
        Hook h = enter(pc, CFA_##name, key); \
        result value = name args; \
        leave(h, CFA_##name, 0, 0, 0); \
        return value; \
    } \
    CFA_INTERPOSE(name)

PASS_THROUGH(void *, malloc, (size_t size), (size), 0);
PASS_THROUGH(void *, realloc, (void *ptr, size_t size), (ptr, size), (uintptr_t)ptr);
PASS_THROUGH(int, posix_memalign, (void **out, size_t alignment, size_t size), (out, alignment, size), 0);
PASS_THROUGH(void *, aligned_alloc, (size_t alignment, size_t size), (alignment, size), 0);

__attribute__((noinline)) static void *cfa_hook_calloc(size_t count, size_t unit) {
    const uintptr_t pc = CALLER_PC;
    Hook h = enter(pc, CFA_calloc, 0);
    void *p = calloc(count, unit);
    leave(h, CFA_calloc, (uintptr_t)p, count, unit);
    return p;
}
CFA_INTERPOSE(calloc);

__attribute__((noinline)) static void cfa_hook_free(void *ptr) {
    const uintptr_t pc = CALLER_PC;
    const uintptr_t old_key = (uintptr_t)ptr;
    Hook h = enter(pc, CFA_free, old_key);
    free(ptr);
    leave(h, CFA_free, old_key, 0, 0);
}
CFA_INTERPOSE(free);
