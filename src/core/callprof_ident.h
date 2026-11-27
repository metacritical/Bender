/* AI-authored experimental copied-metadata identity primitive; owner-thread only. */
#ifndef BENDER_CALLPROF_IDENT_H
#define BENDER_CALLPROF_IDENT_H
#ifdef BENDER_CALLPROF
#include <stdint.h>
#include <stddef.h>
#define CALLPROF_IDENT_CAPACITY 128
#define CALLPROF_IDENT_STRING_MAX 128
#define CALLPROF_IDENT_NONE 0u
/* Strings are raw bytes; NULL differs from a non-NULL empty string.
 * words must contain length readable words for this call only. Callers must
 * supply stable plain snapshots for the duration of the call. No supplied
 * pointer is ever dereferenced after the call. */
typedef struct {
    const void *address;
    const unsigned char *name, *source;
    size_t name_len, source_len;
    int32_t line;
    const uint32_t *words;
    uint32_t length;
} CallprofIdentInput;
typedef struct {
    unsigned char name[CALLPROF_IDENT_STRING_MAX], source[CALLPROF_IDENT_STRING_MAX];
    uint16_t name_len, source_len;
    unsigned char name_present, source_present;
    int32_t line;
    uint32_t length;
    uint64_t fingerprint;
} CallprofIdentKey;
typedef struct { uintptr_t address; uint32_t id; unsigned char occupied; } CallprofIdentSlot;
enum { CALLPROF_IDENT_LOSS_CAPACITY = 1, CALLPROF_IDENT_LOSS_INPUT = 2,
       CALLPROF_IDENT_LOSS_EPOCH = 4, CALLPROF_IDENT_LOSS_KEYS = 8 };
typedef struct {
    CallprofIdentSlot slots[CALLPROF_IDENT_CAPACITY];
    CallprofIdentKey keys[CALLPROF_IDENT_CAPACITY];
    uint32_t count;
    uint64_t epoch, dropped, overflow;
    unsigned loss;
} CallprofIdent;
/* The caller owns this fixed arena; initialize once before use. All operations
 * are owner-thread-only. Every hit validates the supplied snapshot. Invalidate
 * discards pointer slots, preserving interned IDs. Fingerprints are 64-bit
 * FNV-1a of length and first/last four words in little-endian byte order;
 * Overlap is sampled once. Hash collisions and unsampled middle-word changes
 * intentionally merge even when underlying bytecode differs. */
void callprof_ident_init(CallprofIdent *cache);
uint32_t callprof_ident_lookup(CallprofIdent *cache, const CallprofIdentInput *input);
int callprof_ident_invalidate(CallprofIdent *cache);
#endif
#endif
