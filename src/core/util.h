/*
* Copyright (c) 2026 Calvin Rose
*
* Permission is hereby granted, free of charge, to any person obtaining a copy
* of this software and associated documentation files (the "Software"), to
* deal in the Software without restriction, including without limitation the
* rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
* sell copies of the Software, and to permit persons to whom the Software is
* furnished to do so, subject to the following conditions:
*
* The above copyright notice and this permission notice shall be included in
* all copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
* FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
* AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
* LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
* FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
* IN THE SOFTWARE.
*/

#ifndef BENDER_UTIL_H_defined
#define BENDER_UTIL_H_defined

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "layout.h"
#endif

#include <stdio.h>
#include <errno.h>
#include <stddef.h>
#include <stdbool.h>
#include <math.h>

/* Locale-independent libc double formatting; preserves C-locale spelling. */
int bender_number_snprintf(char *dst, size_t size, const char *fmt, double x);

/* AI-authored 32-bit shift semantics: never shift signed values or by 32. */
static inline int32_t bender_shift_signed(uint32_t u) {
    return (int32_t)(u <= INT32_MAX ? (int64_t)u : (int64_t)u - INT64_C(4294967296));
}
static inline int32_t bender_shl32(int32_t x, int32_t n) {
    return bender_shift_signed((uint32_t)((uintmax_t)(uint32_t)x << ((uint32_t)n & 31u)));
}
static inline int32_t bender_shr32(int32_t x, int32_t n) {
    uint32_t k = (uint32_t)n & 31u, u = (uint32_t)x;
    uint32_t r = (uint32_t)((uintmax_t)u >> k);
    if (x < 0 && k) r |= (uint32_t)((uintmax_t)UINT32_MAX << (32u - k));
    return bender_shift_signed(r);
}
static inline uint32_t bender_ushr32(uint32_t x, int32_t n) {
    return (uint32_t)((uintmax_t)x >> ((uint32_t)n & 31u));
}

/* AI-authored 64-bit shift semantics for int/s64 and int/u64 (Java's long):
 * the count's low 6 bits are used (-1 acts as 63, 64 as 0), left shifts
 * wrap, s64 right shifts are arithmetic and u64 right shifts logical. Only
 * uintmax_t values (unsigned, at least 64 bits, never promoted to a signed
 * type) are shifted, always by 0..63; results return to int64_t only through
 * the exact conversion in bender_shift_signed64. */
static inline unsigned bender_shift_count64(uint64_t n) {
    return (unsigned)(n & 63u);
}
static inline int64_t bender_shift_signed64(uint64_t u) {
    return u <= (uint64_t)INT64_MAX ? (int64_t)u : -(int64_t)(UINT64_MAX - u) - 1;
}
static inline uint64_t bender_ushl64(uint64_t x, uint64_t n) {
    return (uint64_t)((uintmax_t)x << bender_shift_count64(n));
}
static inline uint64_t bender_ushr64(uint64_t x, uint64_t n) {
    return (uint64_t)((uintmax_t)x >> bender_shift_count64(n));
}
static inline int64_t bender_shl64(int64_t x, int64_t n) {
    return bender_shift_signed64(bender_ushl64((uint64_t)x, (uint64_t)n));
}
static inline int64_t bender_shr64(int64_t x, int64_t n) {
    unsigned k = bender_shift_count64((uint64_t)n);
    uint64_t r = bender_ushr64((uint64_t)x, k);
    if (x < 0 && k) r |= (uint64_t)((uintmax_t)UINT64_MAX << (64u - k));
    return bender_shift_signed64(r);
}

/* True only for IEEE negative zero. -0.0 compares equal to 0 and passes
 * every integer-range test, so encoders that shorten integral doubles to
 * integers (LOAD_INTEGER, marshal's int form) must check this first or the
 * sign is lost. */
static inline int bender_is_negzero(double x) {
    return x == 0.0 && signbit(x);
}
/* Sign-exact value identity (signed_zero.c). bender_equals and value-keyed
 * tables treat -0.0 as 0, so constant-pool sharing and marshal reference
 * sharing must not merge [0 -0.0] with [-0.0 0]. bender_signed_same: equal
 * and the same in every nested zero sign. bender_signed_table_find: the
 * bucket of a value-keyed table holding a key equal to x (NULL if none),
 * *same = 1 when that key is also sign-exact. bender_signed_table_hit_same:
 * after bender_table_get(t, x) hits, is the key it matched (prototype
 * chain included) sign-exact with x? All are iterative (exact at any
 * depth) and linear in the unshared part of the values; pointer-equal
 * sub-structure is not walked. */
int bender_signed_same(Bender x, Bender y);
const BenderKV *bender_signed_table_find(const BenderTable *t, Bender x, int *same);
int bender_signed_table_hit_same(BenderTable *t, Bender x);
/* LB_UNSAFE_CFUNCTION_ORIGINAL payload (marsh_native_original.c): append a
 * native wrapper's boxed original as a self-contained image; read one and
 * install it as the VM-owned fallback of key (built as a host birth, so a
 * strict receiving fiber cannot make the install fail). */
void bender_marshal_native_original(BenderBuffer *buf, Bender original, int flags);
const uint8_t *bender_unmarshal_native_original(BenderCFunction key,
        const uint8_t *data, const uint8_t *end, int flags);
/* Java's >>> on long: a logical right shift of the int64 bit pattern, so a
 * negative x gives a nonnegative result for any masked count 1..63. */
static inline int64_t bender_lshr64(int64_t x, int64_t n) {
    return bender_shift_signed64(bender_ushr64((uint64_t)x, (uint64_t)n));
}

#ifdef BENDER_EV
#ifndef BENDER_WINDOWS
#include <pthread.h>
#endif
#endif

#if !defined(BENDER_REDUCED_OS) || !defined(BENDER_SINGLE_THREADED)
#include <time.h>
#define BENDER_GETTIME
#endif

/* Handle runtime errors */
#ifndef BENDER_EXIT
#include <stdio.h>
#define BENDER_EXIT(m) do { \
    fprintf(stderr, "bender abort at %s:%d: %s\n",\
        __FILE__,\
        __LINE__,\
        (m));\
    abort();\
} while (0)
#endif

#define BENDER_MARSHAL_DECREF 0x40000

#define bender_assert(c, m) do { \
    if (!(c)) BENDER_EXIT((m)); \
} while (0)

/* Utils */
uint32_t bender_hash_mix(uint32_t input, uint32_t more);
/* Ordered store pairing with bender_atomic_load's acquire (capi.c). */
void bender_atomic_store_release(BenderAtomicInt volatile *x, BenderAtomicInt v);

#define bender_maphash(cap, hash) ((uint32_t)(hash) & (cap - 1))

/* bender_bitwise_same is true when x and y are the same type and bits,
 * guarded for the nanboxed implementation */
#if defined(BENDER_NANBOX_64) || defined(BENDER_NANBOX_32)
#define bender_bitwise_same(x, y) (bender_u64(x) == bender_u64(y))
#else
#define bender_bitwise_same(x, y) ((x).type == (y).type && bender_u64(x) == bender_u64(y))
#endif

/* G0a byte-only scratch. Never wrap buffer as a Bender value or let it escape.
 * gc_fallback selects the original GC-buffer path when the switch is off. */
typedef struct {
    BenderBuffer buffer;
    BenderBuffer *active;
    BenderFiber *owner;
} BenderStringScratch;
BenderBuffer *bender_string_scratch(BenderStringScratch *s, int32_t capacity, int gc_fallback);
void bender_string_scratch_end(BenderStringScratch *s);

/* Compare a stored key with a lookup key. Most types are equal only when bitwise identical, so
 * bender_equals only runs for zero (since 0.0 and -0.0 are equal), strings, tuples, structs and abstract
 * types. NaN is never stored as a key, so we skip it. */
/* Presence test of an environment switch, read once on first use: getenv
 * scans environ on every call, which is real cost on per-message, per-spawn
 * or per-collection paths. Set such switches at process start; changing them
 * later with os/setenv has no effect. Racing first reads from several
 * threads all store the same value, so the int slot needs no lock. */
static inline int bender_env_flag_once(volatile int *slot, const char *name) {
    int v = *slot;
    if (v < 0) {
        v = (NULL != getenv(name)) ? 1 : 0;
        *slot = v;
    }
    return v;
}

static inline int bender_key_equals(Bender stored, Bender key) {
    if (bender_bitwise_same(stored, key)) return 1;
    switch (bender_type(key)) {
        case BENDER_NUMBER:
            return bender_unwrap_number(key) == 0 && bender_equals(stored, key);
        case BENDER_STRING:
            /* String probes need byte equality only when the stored key
             * is also a string. Keep container and abstract dispatch out
             * of this path. AI-authored by OpenAI GPT-6.2 Astra. */
            return bender_checktype(stored, BENDER_STRING) &&
                   bender_string_equal(bender_unwrap_string(stored), bender_unwrap_string(key));
        case BENDER_TUPLE:
        case BENDER_STRUCT:
        case BENDER_ABSTRACT:
            return bender_equals(stored, key);
        default:
            return 0;
    }
}

int bender_valid_utf8(const uint8_t *str, int32_t len);

int bender_is_symbol_char(uint8_t c);

extern const char bender_base64[65];

int32_t bender_array_calchash(const Bender *array, int32_t len);

int32_t bender_kv_calchash(const BenderKV *kvs, int32_t len);

int32_t bender_string_calchash(const uint8_t *str, int32_t len);

int32_t bender_tablen(int32_t n);

void safe_memcpy(void *dest, const void *src, size_t len);

void bender_buffer_push_types(BenderBuffer *buffer, int types);

const BenderKV *bender_dict_find(const BenderKV *buckets, int32_t cap, Bender key);

void bender_memempty(BenderKV *mem, int32_t count);

void *bender_memalloc_empty(int32_t count);

BenderTable *bender_get_core_table(const char *name);

void bender_def_addflags(BenderFuncDef *def);

void bender_buffer_dtostr(BenderBuffer *buffer, double x);

const char *bender_strerror(int e);

const void *bender_strbinsearch(
    const void *tab,
    size_t tabcount,
    size_t itemsize,
    const uint8_t *key);

void bender_buffer_format(
    BenderBuffer *b,
    const char *strfrmt,
    int32_t argstart,
    int32_t argc,
    Bender *argv);

Bender bender_next_impl(Bender ds, Bender key, int is_interpreter);

BenderBinding bender_binding_from_entry(Bender entry);

BenderByteView bender_text_substitution(
    Bender *subst,
    const uint8_t *bytes,
    uint32_t len,
    BenderArray *extra_args);

const BenderKV *bender_dict_find_keyword(
    const BenderKV *buckets,
    int32_t cap,
    const uint8_t *cstr,
    int32_t cstr_len);

Bender bender_table_get_keyword(BenderTable *t, const char *keyword);

/* P3.4 bookkeeping put (marshal memo, threaded registry): like
 * bender_table_put but generational-dirty only (no xfb record, no
 * export panic). */
void bender_table_put_raw(BenderTable *t, Bender key, Bender value);

/* Registry functions */
void bender_registry_put(
    BenderCFunction key,
    const char *name,
    const char *name_prefix,
    const char *source_file,
    int32_t source_line);
BenderCFunRegistry *bender_registry_get(BenderCFunction key);

/* Inside the bender core, defining globals is different
 * at bootstrap time and normal runtime */
#ifdef BENDER_BOOTSTRAP
#define BENDER_CORE_REG BENDER_REG
#define BENDER_CORE_FN BENDER_FN
#define BENDER_CORE_DEF BENDER_DEF
#define bender_core_def_sm bender_def_sm
#define bender_core_cfuns_ext bender_cfuns_ext
#else
#define BENDER_CORE_REG BENDER_REG_S
#define BENDER_CORE_FN BENDER_FN_S
#define BENDER_CORE_DEF(ENV, NAME, X, DOC) bender_core_def_sm(ENV, NAME, X, DOC, NULL, 0)
void bender_core_def_sm(BenderTable *env, const char *name, Bender x, const void *p, const void *sf, int32_t sl);
void bender_core_cfuns_ext(BenderTable *env, const char *regprefix, const BenderRegExt *cfuns);
#endif

/* Clock gettime */
#ifdef BENDER_GETTIME
enum BenderTimeSource {
    BENDER_TIME_REALTIME,
    BENDER_TIME_MONOTONIC,
    BENDER_TIME_CPUTIME
};
int bender_gettime(struct timespec *spec, enum BenderTimeSource source);
#endif

#ifdef BENDER_BOOTSTRAP
extern int64_t total_instruction_count;
extern int64_t total_optimize_fixpoint_loops;
extern int64_t total_funcdefs_optimized;
#endif

/* strdup */
#ifdef BENDER_WINDOWS
#define strdup(x) _strdup(x)
#endif

/* Safely allocate arrays */
void *array_allocate(size_t element_size, int32_t count);

#ifdef BENDER_EXPERIMENTAL_ARRAY_INLINE8
/* Experimental compiled-in ownership contract, even when new births are off.
 * Default builds neither reserve nor interpret this per-array custom bit. */
#define BENDER_ARRAY_FLAG_INLINE8 0x10000u
BenderArray *bender_array_vm8(const Bender *elements);
#endif

/* Use LoadLibrary on windows or dlopen on posix to load dynamic libraries
 * with native code. */
#if defined(BENDER_NO_DYNAMIC_MODULES)
typedef int Clib;
#define load_clib(name) ((void) name, 0)
#define symbol_clib(lib, sym) ((void) lib, (void) sym, NULL)
const char *error_clib(void);
#define free_clib(c) ((void) (c), 0)
#elif defined(BENDER_WINDOWS)
#include <windows.h>
typedef HINSTANCE Clib;
void *symbol_clib(Clib clib, const char *sym);
void free_clib(Clib clib);
Clib load_clib(const char *name);
char *error_clib(void);
#else
#include <dlfcn.h>
typedef void *Clib;
#define load_clib(name) dlopen((name), RTLD_NOW)
#define free_clib(lib) dlclose((lib))
#define symbol_clib(lib, sym) dlsym((lib), (sym))
#define error_clib dlerror
#endif
char *get_processed_name(const char *name);

#ifdef BENDER_PLAN9
#define RETRY_EINTR(RC, CALL) (RC) = CALL;
#else
#define RETRY_EINTR(RC, CALL) do { (RC) = CALL; } while((RC) < 0 && errno == EINTR)
#endif

#ifdef BENDER_EV
#ifdef BENDER_WINDOWS
#include <winsock2.h>
#include <windows.h>
#include <io.h>
typedef struct {
    union {
        OVERLAPPED overlapped;
        WSAOVERLAPPED wsaoverlapped;
    } as;
    uint32_t bytes_transfered;
} BenderOverlapped;
#endif
#endif

/* Initialize builtin libraries */
void bender_lib_io(BenderTable *env);
void bender_lib_math(BenderTable *env);
void bender_lib_lazyseq(BenderTable *env);
void bender_lib_fn_multi(BenderTable *env);
/* AI-authored (fn_multi.c): for code that starts a function with a fixed
 * argument count of its own choosing (fibers, tasks, threads, procs).
 * bender_function_accepts: would a call with n arguments enter a body (a
 * multi-arity dispatcher checks its clause table)? bender_multi_resolve_entry:
 * a dispatcher's clause for the smallest argc in [0, maxargs] that has one,
 * or NULL if none does; any other function is returned unchanged. */
int bender_function_accepts(BenderFunction *f, int32_t n);
BenderFunction *bender_multi_resolve_entry(BenderFunction *f, int32_t maxargs);
void bender_lib_array(BenderTable *env);
void bender_lib_tuple(BenderTable *env);
void bender_lib_buffer(BenderTable *env);
void bender_lib_tvec(BenderTable *env);
void bender_lib_linalg(BenderTable *env);
void bender_lib_table(BenderTable *env);
void bender_lib_struct(BenderTable *env);
void bender_lib_fiber(BenderTable *env);
void bender_lib_os(BenderTable *env);
void bender_lib_string(BenderTable *env);
void bender_lib_string_bulk(BenderTable *env);
void bender_lib_marsh(BenderTable *env);
void bender_lib_parse(BenderTable *env);
#ifdef BENDER_ASSEMBLER
void bender_lib_asm(BenderTable *env);
#endif
void bender_lib_compile(BenderTable *env);
void bender_lib_debug(BenderTable *env);
#ifdef BENDER_PEG
void bender_lib_peg(BenderTable *env);
#endif
#ifdef BENDER_INT_TYPES
void bender_lib_inttypes(BenderTable *env);
#endif
#ifdef BENDER_NET
void bender_lib_net(BenderTable *env);
extern const BenderAbstractType bender_address_type;
#endif
/* AI-authored: gc_stats.c, the gcstats core function. */
void bender_lib_gcstats(BenderTable *env);
#ifdef BENDER_EV
void bender_lib_ev(BenderTable *env);
void bender_lib_proc(BenderTable *env);
void bender_ev_mark(void);
/* Erlang-parity messaging fix: scoped-minor-only variant of
 * bender_ev_mark that shallow-marks queued fibers (reachable bit only,
 * no stack walk) instead of fully marking them. See gc.h's
 * bender_gc_mark_fiber_shallow and docs/internals/proc-lanes.md. */
void bender_ev_mark_shallow(void);
void bender_ev_retire_live_procs(void);
/* Drain ready I/O and expired timers once, without blocking or running tasks. */
void bender_loop1_poll_now(void);
void bender_async_start_fiber(BenderFiber *fiber, BenderStream *stream, BenderAsyncMode mode, BenderEVCallback callback, void *state);
int bender_make_pipe(BenderHandle handles[2], int mode);
#ifdef BENDER_FILEWATCH
void bender_lib_filewatch(BenderTable *env);
#endif
#endif
#ifdef BENDER_FFI
void bender_lib_ffi(BenderTable *env);
/* AI-authored: shared C-layout engine bridge (record_layout.c). */
void bender_ffi_type_layout(Bender x, size_t *size, size_t *align);
void bender_lib_record_layout(BenderTable *env);
#endif

/* AI-authored (verifier safety, bytecode.c): text for a bender_verify status. */
const char *bender_verify_message(int status);

#ifdef BENDER_EV
/* P2 wake (ev.c): runtime-internal cross-VM post (never from a signal
 * handler). Queued in memory; wakes the target only when it is asleep. */
void bender_ev_post_internal(BenderVM *vm, BenderCallback cb, BenderEVGenericMessage msg);
int bender_p2_wake_on(void);
/* P2 runnext (ev.c): wake fiber at the head of the run queue. */
void bender_schedule_runnext(BenderFiber *fiber, Bender value);
#endif

#endif

/* AI-authored array backing-store ownership interface. */
#ifndef BENDER_AMALG
#include "array_cells.h"
#endif
