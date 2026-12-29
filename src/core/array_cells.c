/* AI-authored D2: per-VM cells in a process-reserved, non-slab range.
 * No header of a malloc allocation is ever probed. Unsupported platforms
 * and reservation exhaustion fall back to the original allocator. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "util.h"
#include "array_cells.h"
#endif
#if defined(BENDER_ARRAY_CELLS) && BENDER_ARRAY_CELLS
#include <string.h>
#include <stdlib.h>
#if !defined(BENDER_WINDOWS) && (defined(__unix__) || defined(__APPLE__))
#include <sys/mman.h>
#include <unistd.h>
#include <pthread.h>
#define AC_POSIX 1
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
#endif
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define AC_ASAN 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__)
#define AC_ASAN 1
#endif
#ifdef AC_ASAN
#include <sanitizer/asan_interface.h>
#define AC_POISON(p,n) ASAN_POISON_MEMORY_REGION(p,n)
#define AC_UNPOISON(p,n) ASAN_UNPOISON_MEMORY_REGION(p,n)
#else
#define AC_POISON(p,n) ((void)0)
#define AC_UNPOISON(p,n) ((void)0)
#endif
#define AC_PAGE 16384u
#define AC_RESERVE ((size_t)1 << 30)
#define AC_OFFSET 256u
#define AC_MAGIC 0x41434332u
/* Bitmap metadata stays readable; every byte of every free cell is poisoned. */
typedef struct AcPage {
    unsigned magic, cls, count, slots;
    uint64_t owner;
    uint64_t used[16];
    struct AcPage *next, *prev, *avail_next, *avail_prev;
} AcPage;
typedef struct {
    AcPage *pages, *avail[4];
    uint64_t owner;
    int enabled;
} AcState;
#ifdef AC_POSIX
static unsigned char *ac_base;
static size_t ac_cursor;
typedef struct AcReturn { struct AcReturn *next; AcPage *page; } AcReturn;
static AcReturn *ac_returned;
static int ac_lock;
static uint64_t ac_identity;
static void ac_enter(void) {
    while (__atomic_exchange_n(&ac_lock, 1, __ATOMIC_ACQUIRE)) {}
}
static void ac_leave(void) { __atomic_store_n(&ac_lock, 0, __ATOMIC_RELEASE); }
static pthread_once_t ac_fork_once = PTHREAD_ONCE_INIT;
static void ac_fork_install(void) {
    if (pthread_atfork(ac_enter, ac_leave, ac_leave)) abort();
}
#endif
static AcState *ac_state(void) {
    AcState *s = bender_vm.array_cells;
    if (!s) {
        s = bender_malloc(sizeof(*s));
        if (!s) BENDER_OUT_OF_MEMORY;
        memset(s, 0, sizeof(*s));
#ifdef AC_POSIX
        if (pthread_once(&ac_fork_once, ac_fork_install)) abort();
        ac_enter();
        if (++ac_identity == 0) abort();
        s->owner = ac_identity;
        ac_leave();
#endif
        const char *e = getenv("BENDER_ARRAY_CELLS");
        s->enabled = e && !strcmp(e, "1");
        bender_vm.array_cells = s;
    }
    return s;
}
static AcPage *ac_owned(void *data) {
#ifdef AC_POSIX
    unsigned char *base = __atomic_load_n(&ac_base, __ATOMIC_ACQUIRE);
    if (base && (uintptr_t)data - (uintptr_t)base < AC_RESERVE) {
        AcPage *p = (AcPage *) ((uintptr_t)data & ~(uintptr_t)(AC_PAGE - 1));
        AcState *s = bender_vm.array_cells;
        if (!s || p->magic != AC_MAGIC || p->owner != s->owner) abort();
        return p;
    }
#else
    (void)data;
#endif
    return NULL;
}
static void ac_remove(AcState *s, AcPage *p) {
    if (p->avail_prev) p->avail_prev->avail_next = p->avail_next;
    else s->avail[p->cls] = p->avail_next;
    if (p->avail_next) p->avail_next->avail_prev = p->avail_prev;
    p->avail_next = p->avail_prev = NULL;
}
static void ac_add(AcState *s, AcPage *p) {
    p->avail_prev = NULL; p->avail_next = s->avail[p->cls];
    if (p->avail_next) p->avail_next->avail_prev = p;
    s->avail[p->cls] = p;
}
static AcPage *ac_page(void) {
#ifdef AC_POSIX
    ac_enter();
    if (!ac_base) {
        void *r = mmap(NULL, AC_RESERVE + AC_PAGE, PROT_NONE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (r != MAP_FAILED) {
            uintptr_t aligned = ((uintptr_t)r + AC_PAGE - 1) & ~(uintptr_t)(AC_PAGE - 1);
            /* Retain the padding too: malloc can never enter our range. */
            __atomic_store_n(&ac_base, (unsigned char *)aligned, __ATOMIC_RELEASE);
        }
    }
    AcPage *p = NULL;
    if (ac_returned) {
        AcReturn *r = ac_returned;
        p = r->page; ac_returned = r->next;
        bender_free(r);
    } else if (ac_base && ac_cursor < AC_RESERVE) {
        p = (AcPage *)(ac_base + ac_cursor);
        if (mprotect(p, AC_PAGE, PROT_READ | PROT_WRITE)) p = NULL;
        else ac_cursor += AC_PAGE;
    }
    ac_leave();
    /* Header only: free payload stays poisoned across page reuse. */
    if (p) AC_UNPOISON(p, AC_OFFSET);
    return p;
#else
    return NULL;
#endif
}
static void ac_put(AcPage *p) {
    AC_POISON(p, AC_PAGE);
#ifdef AC_POSIX
    /* Side links survive discard without touching the returned cell page. */
    AcReturn *r = bender_malloc(sizeof(*r));
    if (!r) BENDER_OUT_OF_MEMORY;
    r->page = p;
    (void) madvise(p, AC_PAGE, MADV_DONTNEED);
    ac_enter();
    r->next = ac_returned; ac_returned = r;
    ac_leave();
#endif
}
void *bender_array_cells_alloc(size_t count) {
    if (count > SIZE_MAX / sizeof(Bender)) return NULL;
    size_t bytes = count * sizeof(Bender);
    AcState *s = ac_state();
    if (!s->enabled || !bytes || bytes > 64) return array_allocate(sizeof(Bender), count);
    unsigned cls = 0;
    while (((size_t)8 << cls) < bytes) cls++;
    AcPage *p = s->avail[cls];
    if (!p) {
        p = ac_page();
        if (!p) return bender_malloc(bytes);
        memset(p, 0, sizeof(*p));
        p->magic = AC_MAGIC; p->cls = cls; p->owner = s->owner;
        p->slots = (AC_PAGE - AC_OFFSET) / (8u << cls);
        /* 8-byte class needs more than 1024 bitmap bits: cap its slots. */
        if (p->slots > 1024) p->slots = 1024;
        p->next = s->pages;
        if (p->next) p->next->prev = p;
        s->pages = p; ac_add(s, p);
        AC_POISON((char *)p + AC_OFFSET, AC_PAGE - AC_OFFSET);
    }
    unsigned slot = 0;
    while (p->used[slot / 64] & ((uint64_t)1 << (slot % 64))) slot++;
    if (slot >= p->slots) abort();
    p->used[slot / 64] |= (uint64_t)1 << (slot % 64);
    if (++p->count == p->slots) ac_remove(s, p);
    void *data = (char *)p + AC_OFFSET + ((size_t)slot * (8u << cls));
    AC_UNPOISON(data, (size_t)8 << cls);
    return data;
}
void bender_array_cells_free(void *data) {
    if (!data) return;
    AcPage *p = ac_owned(data);
    if (!p) { bender_free(data); return; }
    AcState *s = bender_vm.array_cells;
    size_t bytes = (size_t)8 << p->cls;
    size_t off = (uintptr_t)data - (uintptr_t)p - AC_OFFSET;
    size_t slot = off / bytes;
    if (off % bytes || slot >= p->slots || !(p->used[slot / 64] & ((uint64_t)1 << (slot % 64)))) abort();
    if (p->count == p->slots) ac_add(s, p);
    p->used[slot / 64] &= ~((uint64_t)1 << (slot % 64));
    p->count--;
    AC_POISON(data, bytes);
    if (!p->count) {
        ac_remove(s, p);
        if (p->prev) p->prev->next = p->next; else s->pages = p->next;
        if (p->next) p->next->prev = p->prev;
        ac_put(p);
    }
}
void *bender_array_cells_resize(void *data, size_t oldbytes, size_t bytes) {
    AcPage *p = ac_owned(data);
    AcState *s = ac_state();
    if (!p && (!s->enabled || bytes > 64 || !bytes)) return bender_realloc(data, bytes);
    if (p && bytes && bytes <= ((size_t)8 << p->cls) && bytes > ((size_t)4 << p->cls)) return data;
    void *next = bender_array_cells_alloc(bytes / sizeof(Bender));
    if (!next) return NULL;
    if (data) memcpy(next, data, oldbytes < bytes ? oldbytes : bytes);
    bender_array_cells_free(data);
    return next;
}
void bender_array_cells_clear(void) {
    AcState *s = bender_vm.array_cells;
    if (!s) return;
    size_t live = 0;
    while (s->pages) {
        AcPage *p = s->pages; s->pages = p->next;
        live += p->count;
        ac_put(p);
    }
    /* Full VM teardown owns every remaining payload. Page headers contain
     * the cell metadata; only the returned-page links are side metadata. */
    if (getenv("BENDER_ARRAY_CELLS_DEBUG"))
        fprintf(stderr, "array-cells: live-at-teardown=%zu\n", live);
    bender_free(s); bender_vm.array_cells = NULL;
}
#endif
