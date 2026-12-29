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

#include <limits.h>

/* Native executors require a verified registry synchronization backend on
 * platforms whose registry implementation has not been independently
 * validated. Keep these guards in the implementation so they cover both the
 * split-source build and generated amalgamation, without affecting ordinary
 * interpreter builds. */
#if defined(BENDER_PLAN9) && defined(BENDER_NATIVE_EXECUTORS)
#error "Plan 9 native executors require the verified registry synchronization backend"
#endif
#if (defined(BENDER_WINDOWS) || defined(_WIN32) || defined(WIN32)) && defined(BENDER_NATIVE_EXECUTORS)
#error "Windows native executors require the verified Windows registry backend"
#endif

/* AI-authored module split: native executor descriptors: exact structural
 * match, revalidation, registration, registry and buckets, lazy attach,
 * epochs and stats. Moved verbatim from src/core/bytecode.c
 * (behavior-preserving refactor); see docs/internals/bytecode-module-map.md. */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "compile.h"
#include "gc.h"
#include "util.h"
#include "vector.h"
#endif
#ifndef BENDER_AMALG
#include "native_captured_state.h"
#include "native_fib_frame.h"
#include "native_rec_runtime.h"
#include "native_array_scan.h"
#endif

/* AI-authored private registry synchronization. Descriptors and their referenced
 * storage must remain immutable and live for the process lifetime. */
#ifdef BENDER_NATIVE_EXECUTORS
#if defined(BENDER_WINDOWS)
#include <windows.h>
static SRWLOCK native_registry_lock = SRWLOCK_INIT;
static void registry_lock(void) { AcquireSRWLockExclusive(&native_registry_lock); }
static void registry_unlock(void) { ReleaseSRWLockExclusive(&native_registry_lock); }
#elif defined(BENDER_POSIX) && !defined(BENDER_PLAN9)
#include <pthread.h>
static pthread_mutex_t native_registry_lock = PTHREAD_MUTEX_INITIALIZER;
static void registry_lock(void) { if (pthread_mutex_lock(&native_registry_lock)) abort(); }
static void registry_unlock(void) { if (pthread_mutex_unlock(&native_registry_lock)) abort(); }
#else
#error "Native registry requires a supported POSIX or Windows synchronization backend"
#endif
#endif
#ifndef BENDER_AMALG
#include "native_registry_internal.h"
#endif

/* Validate on entry, never on generated inner-loop label transitions. Native
 * code cannot call, allocate, or expose control to code that can mutate a def.
 * Stage 2 admits explicit VM-boundary opcodes (calls, pushes, collection
 * access/mutation, allocation, division): the generated code exits to the
 * VM at the boundary's original unexecuted PC, so boundaries are never
 * executed natively but their words are still compared exactly. Opaque
 * constant entries only assert that a pool index exists; the live value is
 * loaded at execution time and never assumed.
 *
 * Split into the exact structural compare (scalars, every word, primitive
 * constant bits, opcode allowlist) and the bytecode well-formedness gate
 * (bender_verify). The structural compare is what the exact-match contract
 * is about and runs at every native entry epoch; bender_verify is
 * deterministic over those same compared fields and the checked environment
 * bounds — only debug symbolmap data falls outside them and no supported path mutates it after
 * creation — so the VM amortizes it to the first validation of a
 * (definition, descriptor) pair. bender_native_matches (both parts) stays
 * the full authority for registration, attachment and direct calls. */
/* AI-authored: only VM re-entry can reuse an opcode scan. Explicit matching
 * accepts prospective descriptors, so it must never cache their pointers.
 * Installed descriptors and their words are immutable for process lifetime.
 * LOAD_UPVALUE additionally depends on the live environment count;
 * SET_UPVALUE has a richer live proof and is never cached here. */
typedef struct {
    const BenderNativeCode *code;
    int32_t environments_length;
} NativeOpcodeProof;

BENDER_HOT static int native_structure_matches(BenderFuncDef *d, const BenderNativeCode *n,
                                               NativeOpcodeProof *last) {
    if (n && (n->frame_contract & BENDER_NATIVE_FORWARD))
        return bender_native_forward_matches(d, n);
    if (!n || !n->execute || !n->words || n->length <= 0 ||
            n->slotcount < 0 || n->arity < 0 || n->min_arity < 0 ||
            n->max_arity < n->min_arity || n->constants_length < 0 ||
            d->bytecode_length != n->length || d->slotcount != n->slotcount ||
            d->arity != n->arity || d->min_arity != n->min_arity ||
            d->max_arity != n->max_arity || d->flags != n->flags ||
            d->constants_length != n->constants_length ||
            d->environments_length < 0 || d->environments_length > 256 ||
            d->defs_length || d->named_args_count ||
            (d->flags & (BENDER_FUNCDEF_FLAG_VARARG | BENDER_FUNCDEF_FLAG_NEEDSENV |
                         BENDER_FUNCDEF_FLAG_STRUCTARG | BENDER_FUNCDEF_FLAG_NAMEDARGS))) return 0;
    /* AI-authored: versioned shift contract (bender.h). 0 = none, 1 = legacy
     * shift boundaries / narrow guarded boxed-main shifts, 2 = masked shifts
     * under the VM's operand guards. A version this runtime does not know
     * promises semantics it cannot check: refuse it, shifts or not. */
    if (n->shift_boundary_contract > 2u) return 0;
    if (n->frame_contract & ~(BENDER_NATIVE_LIGHT_FRAME | BENDER_NATIVE_DEFER_PC |
                              BENDER_NATIVE_CAPTURED_NUMERIC | BENDER_NATIVE_CAPTURE_READ)) return 0;
    if ((n->frame_contract & BENDER_NATIVE_CAPTURE_READ) &&
            (n->frame_contract != BENDER_NATIVE_CAPTURE_READ || !d->environments_length ||
             n->known_capture_mask)) return 0;
    if (!n->region_mask || n->region_mask_words != (n->length + 63) / 64) return 0;
    if (memcmp(d->bytecode, n->words, (size_t)n->length * sizeof(uint32_t))) return 0;
    for (int32_t i = 0; i < n->constants_length; i++) {
        if (!n->constants) return 0;
        const BenderNativeConstant *c = n->constants + i;
        if (c->type == (BenderType)BENDER_NATIVE_OPAQUE) continue; /* live pool load; no identity assumed */
        Bender x = d->constants[i];
        if (!bender_checktype(x, c->type)) return 0;
        switch (c->type) {
            case BENDER_NUMBER: {
                double v = bender_unwrap_number(x);
                if (memcmp(&v, &c->number, sizeof(double))) return 0;
                break;
            }
            case BENDER_BOOLEAN:
                if (bender_unwrap_boolean(x) != (c->number != 0)) return 0;
                break;
            case BENDER_NIL: break;
            default: return 0;
        }
    }
    /* The bounded captured prefix has one entry and owns its VM-only suffix.
     * Recheck the live environment mapping on every structural proof. */
    if (n->frame_contract & BENDER_NATIVE_CAPTURED_NUMERIC)
        return bender_native_captured_numeric_matches(d, n);
#ifdef BENDER_NATIVE_FIB_FRAME_SUPPORTED
    /* All ten words matched the hidden immutable descriptor above. This is
     * a separate admission, not permission for generic executors to use lds. */
    if (n == &bender_native_fib_frame_code) return d->environments_length == 0;
#endif
    if (last && last->code == n && last->environments_length == d->environments_length) return 1;
    for (int32_t i = 0; i < n->length; i++) {
        switch (n->words[i] & 0xFF) {
            case JOP_LOAD_SELF:
                /* AI-authored: a light-frame descriptor (frame_contract 1)
                 * lowers lds at any PC. Everything else keeps the single
                 * allowlisted PC 0 form of the array-scan/recursion tiers. */
                if (n->frame_contract & BENDER_NATIVE_LIGHT_FRAME) break;
                if (i != 0 || d->environments_length ||
                        !(bender_native_array_scan_vm_self(n) || bender_native_rec_vm_self(n))) return 0;
                break;
            case JOP_NOOP: case JOP_RETURN: case JOP_RETURN_NIL:
            case JOP_LOAD_NIL: case JOP_LOAD_TRUE: case JOP_LOAD_FALSE:
                break;
            case JOP_SET_UPVALUE:
                /* AI-authored: this single store is admitted only with the
                 * complete captured-state descriptor and definition proof. */
                if ((n->frame_contract & BENDER_NATIVE_CAPTURE_READ) ||
                        i != 7 || !bender_native_captured_state_matches(d, n)) return 0;
                last = NULL;
                break;
            case JOP_LOAD_UPVALUE:
                /* Environment count is instance-independent but not stored in
                 * the descriptor. Recheck its verifier obligation each epoch;
                 * captured slot C remains a per-instance execution guard. */
                if ((int32_t)((n->words[i] >> 16) & 0xFF) >= d->environments_length) return 0;
                break;
            case JOP_LOAD_INTEGER: case JOP_LOAD_CONSTANT:
            case JOP_MOVE_NEAR: case JOP_MOVE_FAR:
            case JOP_ADD: case JOP_ADD_NUM: case JOP_ADD_IMMEDIATE:
            case JOP_SUBTRACT: case JOP_SUBTRACT_NUM: case JOP_SUBTRACT_IMMEDIATE:
            case JOP_MULTIPLY: case JOP_MULTIPLY_NUM: case JOP_MULTIPLY_IMMEDIATE:
            case JOP_LESS_THAN: case JOP_LESS_THAN_IMMEDIATE:
            case JOP_GREATER_THAN: case JOP_GREATER_THAN_IMMEDIATE:
            case JOP_LESS_THAN_EQUAL: case JOP_GREATER_THAN_EQUAL:
            case JOP_EQUALS: case JOP_EQUALS_IMMEDIATE:
            case JOP_NOT_EQUALS: case JOP_NOT_EQUALS_IMMEDIATE:
            case JOP_JUMP: case JOP_JUMP_IF: case JOP_JUMP_IF_NOT:
            case JOP_JUMP_IF_NIL: case JOP_JUMP_IF_NOT_NIL:
            /* Stage 2: exact words for guarded native ops and VM boundaries. */
            case JOP_CALL: case JOP_TAILCALL:
            /* AI-authored (bytecode increment 2): call superinstructions,
             * emitted through the same call ladder as JOP_CALL. */
            case JOP_CALL_K: case JOP_CALL_I: case JOP_CALL_1:
            case JOP_PUSH: case JOP_PUSH_2: case JOP_PUSH_3:
            /* AI-authored: emitted as a pre-effect VM boundary. The VM
             * validates the splice, grows the argument stack and polls GC. */
            case JOP_PUSH_ARRAY:
            case JOP_GET: case JOP_IN: case JOP_IN_IMMEDIATE: case JOP_GET_INDEX:
            case JOP_LENGTH: case JOP_NEXT:
            case JOP_PUT: case JOP_PUT_INDEX:
            case JOP_MAKE_ARRAY: case JOP_MAKE_BUFFER:
            case JOP_MAKE_TUPLE: case JOP_MAKE_SCRATCH_TUPLE:
            case JOP_MAKE_STRING: case JOP_MAKE_STRUCT:
            case JOP_MAKE_TABLE: case JOP_MAKE_BRACKET_TUPLE:
            /* AI-authored (Phase 3e): executors always leave to the VM at
             * an `err` (an assert or error in a loop), which raises it. */
            case JOP_ERROR:
            case JOP_BAND: case JOP_BOR: case JOP_BXOR: case JOP_BNOT: break;
            case JOP_BOR_IMMEDIATE:
                if (!n->shift_boundary_contract) return 0;
                break;
            /* AI-authored (Phase 3b): helper bodies (tools/native-helper-
             * body.ben) evaluate these under the VM's exact operand guards;
             * only a versioned descriptor (shape) may carry them. */
            case JOP_BAND_IMMEDIATE: case JOP_BXOR_IMMEDIATE:
                if (!n->shift_boundary_contract) return 0;
                break;
            case JOP_SHIFT_LEFT: case JOP_SHIFT_LEFT_IMMEDIATE:
            case JOP_SHIFT_RIGHT: case JOP_SHIFT_RIGHT_IMMEDIATE:
            case JOP_SHIFT_RIGHT_UNSIGNED: case JOP_SHIFT_RIGHT_UNSIGNED_IMMEDIATE:
                /* Only a reviewed descriptor contract admits these words:
                 * 1 (VM boundaries or the boxed main region's narrow guarded
                 * slim, still exact under masked VM semantics) or 2 (masked
                 * native shifts under VM operand guards). Zero, including
                 * older unmarked descriptors, is refused. */
                if (!n->shift_boundary_contract) return 0;
                break;
            case JOP_DIVIDE: case JOP_DIVIDE_NUM:
            case JOP_DIVIDE_IMMEDIATE: case JOP_DIVIDE_FLOOR:
            case JOP_MODULO: case JOP_REMAINDER: break;
            default: return 0; /* Includes every breakpoint bit. */
        }
    }
    if (last) {
        last->code = n;
        last->environments_length = d->environments_length;
    }
    return 1;
}

int bender_native_matches(BenderFuncDef *d, const BenderNativeCode *n) {
    return native_structure_matches(d, n, NULL) && bender_verify(d) == 0;
}

/* AI-authored private-sidecar proof replay. Keep the live structural and
 * symbol-map checks; reuse only well-formedness of the immutable words. */
int bender_native_matches_proven_words(BenderFuncDef *d, const BenderNativeCode *n) {
    return native_structure_matches(d, n, NULL) && bender_verify_symbolmap(d) == 0;
}

/* VM region re-entry validation for a definition with a descriptor set:
 * run the exact structural compare, amortizing bender_verify to the first
 * validation of this (definition, descriptor) pair (deterministic over
 * the structurally compared fields). Updates the definition's validation
 * cache on success; a failure leaves the cache untouched so the next
 * region entry re-runs the compare. Keep the miss path out of the native
 * trampoline: Clang otherwise hoists the TLS cache-address lookup ahead of
 * every executor call, including the much more frequent epoch-cache hits. */
#if defined(BENDER_NATIVE_EXECUTORS) && (defined(__GNUC__) || defined(__clang__))
__attribute__((noinline))
#endif
int bender_native_revalidate(BenderFuncDef *d) {
    const BenderNativeCode *n = d->native_code;
    if (d->native_verified == n && d->native_verified_epoch == bender_vm.native_epoch)
        return 1;
    /* A failed proof also drops the inline identity cache
     * (native_inline_epoch, code-mutation epoch): otherwise a definition
     * edited in a way only this full compare notices could keep inline
     * bodies running while region entry already refuses it. */
    NativeOpcodeProof *proof = NULL;
#ifdef BENDER_NATIVE_EXECUTORS
    static BENDER_THREAD_LOCAL NativeOpcodeProof last;
    if (d->native_verified == n) proof = &last;
#endif
    if (!native_structure_matches(d, n, proof)) { d->native_inline_epoch = 0; return 0; }
    if (d->native_verified != n && bender_verify(d) != 0) { d->native_inline_epoch = 0; return 0; }
    d->native_verified = n;
    d->native_verified_epoch = bender_vm.native_epoch;
    return 1;
}

int bender_native_register(BenderFunction *f, const BenderNativeCode *n) {
    f->def->native_code = NULL;
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_matches(f->def, n)) {
        f->def->native_code = n;
        bender_vm.native_possible = 1;
        bender_native_gate_refresh();
        /* Validation just ran; seed the re-entry cache at this epoch. */
        f->def->native_verified = n;
        f->def->native_verified_epoch = bender_vm.native_epoch;
        return 1;
    }
#else
    (void)n;
#endif
    return 0;
}

/* ---- Stage 2: descriptor registry and lazy structural attachment ----
 * Linked descriptors are published once at module init. Definitions
 * encountered by the VM (imported image constants, unmarshaled closures,
 * later evaluation) attach lazily: the first VM attach point after
 * publication (frame entry, return into the frame, a taken backward
 * branch, run_vm entry; src/core/vm_native_attach.h) tries the unique
 * structurally-matching descriptor once per generation.
 * The registry is indexed by a cheap exact key (scalar shape fields plus
 * a rolling hash over every bytecode word, computed once at publish), so
 * an attach attempt hashes the definition once and runs the full
 * bender_native_matches exact compare only on a key hit — definitions
 * with no key hit do zero verify work. Names and keys never decide
 * attachment; bender_native_matches does. */

/* AI-authored: real programs emit hundreds of descriptors once private module
 * functions are registered (ttfx: 902). The old cap of 256 silently dropped
 * every descriptor past it, so those definitions could never attach. The
 * tables are static and small (~20 bytes per slot). */
#define BENDER_NATIVE_REGISTRY_MAX 4096
#define BENDER_NATIVE_REGISTRY_BUCKETS 4096u /* power of two */

#ifdef BENDER_NATIVE_EXECUTORS
static const BenderNativeCode *native_registry[BENDER_NATIVE_REGISTRY_MAX];
static uint8_t native_registry_forward[BENDER_NATIVE_REGISTRY_MAX];
static uint64_t native_registry_keys[BENDER_NATIVE_REGISTRY_MAX];
static int32_t native_registry_buckets[BENDER_NATIVE_REGISTRY_BUCKETS]; /* head idx+1, 0 empty */
static int32_t native_registry_chain[BENDER_NATIVE_REGISTRY_MAX]; /* next idx, -1 end */
static int32_t native_registry_len;
static uint64_t native_registry_overflows; /* adds refused: registry full */
static uint32_t native_registry_gen;
static int native_registry_poison;
static int native_registry_warned;

/* AI-authored skip-only mirror: all accesses are atomic. The ordinary
 * generation remains protected by the registry mutex on every platform. */
#if defined(_MSC_VER) && defined(_WIN32) && (defined(_M_IX86) || defined(_M_X64) || defined(_M_ARM64))
#include <intrin.h>
typedef char registry_long_is_32_bits[(sizeof(long) == 4) ? 1 : -1];
__declspec(align(4)) static volatile long native_registry_hint;
#define registry_publish_hint() ((void)_InterlockedExchange(&native_registry_hint, (long)native_registry_gen))
#define registry_load_hint() ((uint32_t)_InterlockedOr(&native_registry_hint, 0))
#elif (defined(__GNUC__) || defined(__clang__)) && defined(__GCC_ATOMIC_INT_LOCK_FREE) && __GCC_ATOMIC_INT_LOCK_FREE == 2 && UINT_MAX == UINT32_MAX
/* GCC does not accept __atomic_always_lock_free in a file-scope array bound
 * (a VLA error, found when the executor tier became the default build); there
 * the __GCC_ATOMIC_INT_LOCK_FREE == 2 test above is the proof. */
#if defined(__clang__)
typedef char registry_atomic_is_lock_free[__atomic_always_lock_free(sizeof(unsigned int), 0) ? 1 : -1];
#endif
static unsigned int native_registry_hint __attribute__((aligned(4)));
#define registry_publish_hint() __atomic_store_n(&native_registry_hint, native_registry_gen, __ATOMIC_RELEASE)
#define registry_load_hint() __atomic_load_n(&native_registry_hint, __ATOMIC_ACQUIRE)
#else
/* No proven lock-free primitive: access the original generation under lock. */
#define registry_publish_hint() ((void)0)
#define registry_load_hint() bender_native_registry_generation()
#endif

#ifdef BENDER_NATIVE_REGISTRY_TESTING
/* Test-only seam: use before publication, never in a production build. */
void bender_native_registry_test_near_wrap(void) {
    registry_lock();
    if (native_registry_len == 0 && native_registry_gen == 0 && !native_registry_poison) {
        native_registry_gen = UINT32_MAX - 1;
        registry_publish_hint();
    }
    registry_unlock();
}
#endif

/* Rolling FNV-1a over the exact scalar shape and every bytecode word.
 * Equal keys are necessary for an exact structural match, never
 * sufficient: the full bender_native_matches word compare still decides
 * (a 64-bit key collision only costs one wasted exact compare). Constant
 * entries are deliberately not hashed. Opaque descriptor entries assume
 * nothing about the live pool value, so hashing the def's actual constant
 * bits could diverge from an exactly-matching opaque descriptor — and
 * could mask the primitive/opaque ambiguity the attach search must still
 * detect. Constants are cheap to compare exactly after a key hit. */
static uint64_t native_shape_key(int32_t length, int32_t slotcount, int32_t arity,
                                 int32_t min_arity, int32_t max_arity, int32_t flags,
                                 int32_t constants_length, const uint32_t *words) {
    uint64_t h = 0xcbf29ce484222325ull;
#define NATIVE_KEY_MIX(x) do { h ^= (uint64_t)(x); h *= 0x100000001b3ull; } while (0)
    NATIVE_KEY_MIX(length);
    NATIVE_KEY_MIX(slotcount);
    NATIVE_KEY_MIX(arity);
    NATIVE_KEY_MIX(min_arity);
    NATIVE_KEY_MIX(max_arity);
    NATIVE_KEY_MIX(flags);
    NATIVE_KEY_MIX(constants_length);
    for (int32_t i = 0; i < length; i++) NATIVE_KEY_MIX(words[i]);
#undef NATIVE_KEY_MIX
    return h;
}

static uint64_t native_def_key(const BenderFuncDef *d) {
    return native_shape_key(d->bytecode_length, d->slotcount, d->arity,
                            d->min_arity, d->max_arity, d->flags,
                            d->constants_length, d->bytecode);
}

/* AI-authored: forwarding only needs proof of absence. Never construct the
 * registry-sized candidate array on a possibly deep native stack. Defer to
 * ordinary lazy attachment even on a collision or an ambiguous key. */
int bender_native_child_unclaimed(const BenderFuncDef *child, uint32_t *generation) {
    uint64_t key = native_def_key(child);
    uint32_t bucket = (uint32_t)key & (BENDER_NATIVE_REGISTRY_BUCKETS - 1);
    registry_lock();
    int clear = !native_registry_poison && native_registry_gen != UINT32_MAX;
    for (int32_t i = native_registry_buckets[bucket] - 1; clear && i >= 0; i = native_registry_chain[i])
        if (native_registry_keys[i] == key) clear = 0;
    if (clear) *generation = native_registry_gen;
    registry_unlock();
    return clear;
}

/* Cheap prefilter before whole-definition validation. */
static int native_shape_prefilter(const BenderFuncDef *d, const BenderNativeCode *n) {
    return d->bytecode_length == n->length && d->slotcount == n->slotcount &&
           d->arity == n->arity && d->min_arity == n->min_arity &&
           d->max_arity == n->max_arity && d->flags == n->flags &&
           d->constants_length == n->constants_length;
}
#endif

int bender_native_region_allowed(const BenderNativeCode *n, uint32_t pc) {
    return n && n->region_mask && pc < (uint32_t)n->length &&
           (n->region_mask[pc >> 6] & (1ull << (pc & 63)));
}

#ifdef BENDER_NATIVE_EXECUTORS
static void native_registry_publish(const BenderNativeCode *n, uint8_t forward) {
    if (!n || !n->execute) return;
    uint64_t key = native_shape_key(n->length, n->slotcount, n->arity,
                                    n->min_arity, n->max_arity, n->flags,
                                    n->constants_length, n->words);
    int warn = 0;
    registry_lock();
    if (native_registry_len < BENDER_NATIVE_REGISTRY_MAX &&
            native_registry_gen != UINT32_MAX && !native_registry_poison) {
        int32_t idx = native_registry_len++;
        uint32_t b = (uint32_t)key & (BENDER_NATIVE_REGISTRY_BUCKETS - 1);
        native_registry[idx] = n;
        native_registry_forward[idx] = forward;
        native_registry_keys[idx] = key;
        native_registry_chain[idx] = native_registry_buckets[b] - 1;
        native_registry_buckets[b] = idx + 1;
    } else {
        if (native_registry_len == BENDER_NATIVE_REGISTRY_MAX) {
            if (native_registry_overflows != UINT64_MAX) native_registry_overflows++;
            if (!native_registry_warned) { native_registry_warned = 1; warn = 1; }
        }
        native_registry_poison = 1;
    }
    if (native_registry_gen != UINT32_MAX) native_registry_gen++;
    registry_publish_hint();
    registry_unlock();
    if (warn) fprintf(stderr, "bender: native descriptor registry full (%d); "
                      "further executors cannot attach\n", BENDER_NATIVE_REGISTRY_MAX);
    bender_vm.native_possible = 1;
    bender_native_gate_refresh();
    bender_vm.native_epoch++; /* conservative: publication can enable attachment */
    bender_vm.native_code_epoch++;
}
#endif

void bender_native_registry_add(const BenderNativeCode *n) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (n && !(n->frame_contract & BENDER_NATIVE_FORWARD))
        native_registry_publish(n, 0);
#else
    (void)n;
#endif
}

void bender_native_forward_registry_add(const BenderNativeForwardCode *forward) {
#if defined(BENDER_NATIVE_EXECUTORS) && defined(BENDER_NANBOX_64)
    if (!forward) return;
    const BenderNativeCode *code = &forward->code;
    if (code->frame_contract != (BENDER_NATIVE_FORWARD | BENDER_NATIVE_DEFER_PC) ||
            !code->words || code->length < 2 || code->length > 64)
        return;
    native_registry_publish(code, 1);
#else
    (void)forward;
#endif
}

/* Called only after the parent words and shape have matched. A frame bit
 * does not establish that the supplied base pointer has a trailing child.
 * Check typed publication under the same lock used to install the slot. */
const BenderNativeForwardCode *bender_native_forward_descriptor(
        const BenderFuncDef *d, const BenderNativeCode *n) {
#ifdef BENDER_NATIVE_EXECUTORS
    uint64_t key = native_def_key(d);
    uint32_t bucket = (uint32_t)key & (BENDER_NATIVE_REGISTRY_BUCKETS - 1);
    const BenderNativeForwardCode *result = NULL;
    registry_lock();
    for (int32_t i = native_registry_buckets[bucket] - 1; i >= 0; i = native_registry_chain[i]) {
        if (native_registry[i] == n && native_registry_forward[i]) {
            result = (const BenderNativeForwardCode *)n;
            break;
        }
    }
    registry_unlock();
    return result;
#else
    (void)d; (void)n;
    return NULL;
#endif
}

void bender_native_invalidate(void) {
    bender_vm.native_epoch++;
    bender_vm.native_code_epoch++;
}

#if defined(BENDER_NATIVE_REGISTRY_TEST) && defined(BENDER_NATIVE_EXECUTORS)
/* AI-authored one-shot test seam, invoked before the count lock. */
void (*bender_native_registry_test_count_hook)(void);
#endif
int bender_native_registry_count(void) {
#ifdef BENDER_NATIVE_EXECUTORS
#ifdef BENDER_NATIVE_REGISTRY_TEST
    if (bender_native_registry_test_count_hook) {
        void (*hook)(void) = bender_native_registry_test_count_hook;
        bender_native_registry_test_count_hook = NULL;
        hook();
    }
#endif
    registry_lock();
    int count = native_registry_len;
    registry_unlock();
    return count;
#else
    return 0;
#endif
}

uint32_t bender_native_registry_generation_hint(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    return registry_load_hint();
#else
    return 0;
#endif
}

uint32_t bender_native_registry_generation(void) {
#ifdef BENDER_NATIVE_EXECUTORS
    registry_lock();
    uint32_t generation = native_registry_gen;
    registry_unlock();
    return generation;
#else
    return 0;
#endif
}

/* The result describes one complete registry generation, but is not an
 * execution lease. Matching/verification happens outside the lock. Retry if
 * publication intervened before the final locked observation. */
BenderNativeRegistrySnapshot bender_native_registry_snapshot(BenderFuncDef *d) {
    BenderNativeRegistrySnapshot result = {0, NULL, 0, 0};
#ifdef BENDER_NATIVE_EXECUTORS
    const BenderNativeCode *candidates[BENDER_NATIVE_REGISTRY_MAX];
    uint64_t key = d ? native_def_key(d) : 0;
    for (;;) {
        int count = 0;
        registry_lock();
        result.generation = native_registry_gen;
        result.poisoned = native_registry_poison;
        if (d && !result.poisoned) {
            uint32_t bucket = (uint32_t)key & (BENDER_NATIVE_REGISTRY_BUCKETS - 1);
            for (int32_t i = native_registry_buckets[bucket] - 1; i >= 0;
                    i = native_registry_chain[i])
                if (native_registry_keys[i] == key) candidates[count++] = native_registry[i];
        }
        registry_unlock();
        result.unique = NULL;
        result.ambiguous = 0;
        for (int i = 0; i < count; i++) {
            if (native_shape_prefilter(d, candidates[i]) && bender_native_matches(d, candidates[i])) {
                if (result.unique) { result.unique = NULL; result.ambiguous = 1; break; }
                result.unique = candidates[i];
            }
        }
        registry_lock();
        int stable = result.generation == native_registry_gen &&
                     result.poisoned == native_registry_poison;
        registry_unlock();
        if (stable) break;
    }
#else
    (void)d;
#endif
    return result;
}

const BenderNativeCode *bender_native_unique_lookup(BenderFuncDef *d) {
#ifdef BENDER_NATIVE_KNOWN_LOOKUP_HOOK
    if (d) BENDER_NATIVE_KNOWN_LOOKUP_HOOK(d);
#endif
    return bender_native_registry_snapshot(d).unique;
}

int bender_native_try_attach(BenderFuncDef *d) {
#ifdef BENDER_NATIVE_EXECUTORS
    d->native_attach_gen = bender_native_registry_generation();
    if (d->native_code) return 1; /* explicit registration already won */
    bender_vm.native_attach_attempts++;
    BenderNativeRegistrySnapshot snapshot = bender_native_registry_snapshot(d);
    d->native_attach_gen = snapshot.generation;
    const BenderNativeCode *unique = snapshot.unique;
    int ambiguous = snapshot.ambiguous;
    int prehits = 0; /* legacy diagnostic; matching now occurs outside the lock */
    (void)prehits;
    if (ambiguous) {
        bender_vm.native_attach_ambiguous++;
        return 0;
    }
    if (!unique) {
        bender_vm.native_attach_nomatch++;
#ifdef BENDER_NATIVE_ATTACH_DEBUG
        fprintf(stderr, "native-attach: no descriptor for def name=%s len=%d slots=%d "
                "arity=%d/%d/%d consts=%d flags=%x envs=%d prehits=%d\n",
                d->name ? (const char *)d->name : "?", d->bytecode_length, d->slotcount,
                d->arity, d->min_arity, d->max_arity, d->constants_length,
                (unsigned)d->flags, d->environments_length, prehits);
#endif
        return 0;
    }
    d->native_code = unique;
    /* Validation just ran; seed the re-entry cache at this epoch. */
    d->native_verified = unique;
    d->native_verified_epoch = bender_vm.native_epoch;
    bender_vm.native_attach_attached++;
#ifdef BENDER_NATIVE_ATTACH_DEBUG
    fprintf(stderr, "native-attach: attached def name=%s len=%d\n",
            d->name ? (const char *)d->name : "?", d->bytecode_length);
#endif
    return 1;
#else
    (void)d;
    return 0;
#endif
}

#ifdef BENDER_NATIVE_EXECUTORS
/* AI-authored (C1): the locked half of the VM's lazy-attach probe. The
 * inline half (src/core/vm_native_attach.h) has seen no descriptor and a
 * stale generation hint; the rest of the former per-dispatch condition
 * follows verbatim. Cold and out of line so an attach point stays small. */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline, cold))
#endif
void bender_native_attach_recheck(BenderFuncDef *d) {
    if (bender_native_registry_count() && d->native_attach_gen != bender_native_registry_generation())
        bender_native_try_attach(d);
}
#endif

/* AI-authored (P3h): the runtime work counters (interpreted dispatches,
 * allocations and requested bytes, barrier calls, collections: the
 * BENDER_NATIVE_STAT_INTERP_DISPATCHES and ALLOCATIONS..GC_PROCESS_MINOR
 * stats) count only once requested. Uncounted, a dispatch carries no
 * per-instruction store (a counted one goes through run_vm's native-entry
 * slow path) and an allocation no read-modify-writes. Telemetry-enabled
 * native images, whose work profile reports them, turn them on in main()
 * before bender_init. Set before any bytecode runs and before other threads
 * start. A runtime built with BENDER_NATIVE_TELEMETRY=0 has no counters. */
int bender_native_work_counting = 0;
void bender_native_work_counters(int on) {
#ifdef BENDER_NATIVE_EXECUTORS
    bender_native_work_counting = on != 0;
#else
    (void)on;
#endif
}

uint64_t bender_native_stat(int which) {
#ifdef BENDER_NATIVE_EXECUTORS
    switch (which) {
        case BENDER_NATIVE_STAT_ATTACH_ATTEMPTS: return bender_vm.native_attach_attempts;
        case BENDER_NATIVE_STAT_ATTACH_ATTACHED: return bender_vm.native_attach_attached;
        case BENDER_NATIVE_STAT_ATTACH_AMBIGUOUS: return bender_vm.native_attach_ambiguous;
        case BENDER_NATIVE_STAT_ATTACH_NOMATCH: return bender_vm.native_attach_nomatch;
        case BENDER_NATIVE_STAT_VM_EXITS: return bender_vm.native_vm_exits;
        case BENDER_NATIVE_STAT_CONTINUATIONS: return bender_vm.native_continuations;
        case BENDER_NATIVE_STAT_KNOWN_CALLS: return bender_vm.native_known_calls;
        case BENDER_NATIVE_STAT_CONTINUATION_REFUSALS: return bender_vm.native_continuation_refusals;
        case BENDER_NATIVE_STAT_NATIVE_RETURNS: return bender_vm.native_returns;
        case BENDER_NATIVE_STAT_INTERP_CALLS: return bender_vm.native_interp_calls;
        case BENDER_NATIVE_STAT_INTERP_DISPATCHES: return bender_vm.native_interp_dispatches;
        case BENDER_NATIVE_STAT_ALLOCATIONS: return bender_vm.work_allocations;
        case BENDER_NATIVE_STAT_ALLOC_BYTES: return bender_vm.work_alloc_bytes;
        case BENDER_NATIVE_STAT_BARRIER_CALLS: return bender_vm.work_barrier_calls;
        case BENDER_NATIVE_STAT_GC_MAJOR: return bender_vm.work_gc_major;
        case BENDER_NATIVE_STAT_GC_MINOR: return bender_vm.work_gc_minor;
        case BENDER_NATIVE_STAT_GC_FIBER_MINOR: return bender_vm.work_gc_fiber_minor;
        case BENDER_NATIVE_STAT_GC_PROCESS_MINOR: return bender_vm.work_gc_process_minor;
        case BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS: {
            registry_lock();
            uint64_t overflows = native_registry_overflows;
            registry_unlock();
            return overflows;
        }
        default: return 0;
    }
#else
    (void)which;
    return 0;
#endif
}

uint64_t bender_native_exit_stat(int opcode) {
#ifdef BENDER_NATIVE_EXECUTORS
    return (opcode >= 0 && opcode < 256) ? bender_vm.native_exit_opcodes[opcode] : 0;
#else
    (void)opcode;
    return 0;
#endif
}
