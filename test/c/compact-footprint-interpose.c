/* AI-authored Stage 2A count-only sentinel, built as a separate Darwin dylib. */
#include "compact-footprint-interpose.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <sys/mman.h>

/* No constructors, TLS, lazy resolution or locks. Inactive calls forward
 * without even touching errno or making a thread-identity query. Beginning
 * and ending epochs requires quiescence outside this dylib (see header). */
_Static_assert(ATOMIC_INT_LOCK_FREE == 2 && ATOMIC_LLONG_LOCK_FREE == 2,
               "the observer requires always-lock-free atomics");
static atomic_int armed;
static atomic_ullong foreign;
static CfpSnapshot owner_counts;
static int owner_forwarding;

int cfp_arm(void) {
    if (!pthread_main_np() || atomic_load_explicit(&armed, memory_order_relaxed))
        return 0;
    owner_counts = (CfpSnapshot){0};
    atomic_store_explicit(&foreign, 0, memory_order_relaxed);
    atomic_store_explicit(&armed, 1, memory_order_release);
    return 1;
}

int cfp_snapshot(CfpSnapshot *out, int stop) {
    if (!pthread_main_np() || !out || owner_forwarding) return 0;
    if (stop) atomic_store_explicit(&armed, 0, memory_order_release);
    *out = owner_counts;
    out->foreign = atomic_load_explicit(&foreign, memory_order_relaxed);
    return 1;
}

int cfp_simulate_reentry(int held) {
    if (!pthread_main_np() || !atomic_load_explicit(&armed, memory_order_relaxed) ||
            (held != 0 && held != 1) || owner_forwarding == held)
        return 0;
    owner_forwarding = held;
    return 1;
}

/* Save incoming errno across bookkeeping and pass it to the real function. */
static inline int enter_hook(void) {
    if (!atomic_load_explicit(&armed, memory_order_acquire)) return 0;
    int *slot = __error(); /* Darwin's already-live libc errno, not observer TLS. */
    int incoming = *slot;
    int count = 0;
    if (!pthread_main_np()) {
        atomic_fetch_add_explicit(&foreign, 1, memory_order_relaxed);
    } else if (owner_forwarding) {
        owner_counts.nested++;
    } else {
        owner_forwarding = 1;
        count = 1;
    }
    *slot = incoming;
    return count;
}

/* Only the owner calls this. No calls or TLS accesses after the real call:
 * these writes cannot affect the real function's outgoing errno. */
static inline void leave_hook(enum CfpSymbol symbol) {
    owner_counts.calls[symbol]++;
    owner_forwarding = 0;
}

/* Each replacement calls the corresponding public original, from THIS
 * image. The standalone test and Mach-O inspection check both sides. */
#define CFP_INTERPOSE(name) \
    __attribute__((used, section("__DATA,__interpose"))) \
    static const struct { __typeof__(&name) replacement, original; } \
    cfp_pair_##name = {cfp_hook_##name, name}

#define CFP_HOOK(result, name, params, args) \
    static result cfp_hook_##name params { \
        int count = enter_hook(); \
        result value = name args; \
        if (count) leave_hook(CFP_##name); \
        return value; \
    } \
    CFP_INTERPOSE(name)

CFP_HOOK(void *, malloc, (size_t size), (size));
CFP_HOOK(void *, calloc, (size_t count_arg, size_t size), (count_arg, size));
CFP_HOOK(void *, realloc, (void *ptr, size_t size), (ptr, size));
CFP_HOOK(int, posix_memalign, (void **out, size_t alignment, size_t size), (out, alignment, size));
CFP_HOOK(void *, aligned_alloc, (size_t alignment, size_t size), (alignment, size));

static void cfp_hook_free(void *ptr) {
    int count = enter_hook();
    free(ptr);
    if (count) leave_hook(CFP_free);
}
CFP_INTERPOSE(free);

CFP_HOOK(void *, mmap, (void *addr, size_t len, int prot, int flags, int fd, off_t offset),
         (addr, len, prot, flags, fd, offset));
CFP_HOOK(int, mprotect, (void *addr, size_t len, int prot), (addr, len, prot));
CFP_HOOK(int, madvise, (void *addr, size_t len, int advice), (addr, len, advice));
CFP_HOOK(int, munmap, (void *addr, size_t len), (addr, len));
