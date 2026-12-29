/* AI-authored record fast paths (docs/internals/records-design.md step 7
 * and step 8): the VM's GET/IN/PUT and call-superinstruction probes and the
 * native N1 probes, all built from record_fast.h, plus the per-descriptor
 * field lookup built at registration. Out of line on purpose: run_vm's
 * text layout is sensitive (docs/internals/code-layout.md), so the VM sites
 * keep one call each and this module sits at the end of the amalgamation.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "util.h"
#include "gc.h"
#include "gc_fast.h"
#include "state.h"
#include "tvec.h"
#include "record.h"
#endif

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include "tvec_layout.h"
#include "num_kind.h"
#include "record_fast.h"

/* Test-only compile switch (as BENDER_TEST_TVEC_SLOW): every record probe
 * misses, so the generic path does all the work. */
#ifdef BENDER_TEST_RECORD_SLOW
#define RECORD_FAST_DISABLED 1
#else
#define RECORD_FAST_DISABLED 0
#endif

/* ---- lookup construction ---- */

/* Largest table tried, in entries (uint16_t each). Types with more fields
 * than fit a perfect hash this size scan field_hashes linearly. */
#define RECORD_LOOKUP_MAX 4096u

void bender_record_build_lookup(BenderRecordType *d) {
    int32_t n = d->nfields;
    if (n <= 0) return;
    uint32_t *hashes = malloc(sizeof(uint32_t) * (size_t) n);
    if (NULL == hashes) return;
    for (int32_t i = 0; i < n; i++)
        hashes[i] = (uint32_t) bender_string_calchash((const uint8_t *) d->field_names[i],
                    (int32_t) d->field_lens[i]);
    d->field_hashes = hashes;
    /* A shift-and-mask perfect hash: the smallest power of two >= 2n, then
     * up to two doublings, each with every shift. Few fields (the common
     * case) almost always succeed at the first size. */
    uint32_t m = 2;
    while (m < 2u * (uint32_t) n) m <<= 1;
    for (int grow = 0; grow < 3 && m <= RECORD_LOOKUP_MAX; grow++, m <<= 1) {
        uint32_t bits = 0;
        while ((1u << bits) < m) bits++;
        uint16_t *tab = malloc(sizeof(uint16_t) * m);
        if (NULL == tab) return;
        for (uint32_t shift = 0; shift + bits <= 32; shift++) {
            memset(tab, 0, sizeof(uint16_t) * m);
            int32_t i;
            for (i = 0; i < n; i++) {
                uint32_t slot = (hashes[i] >> shift) & (m - 1);
                if (tab[slot]) break;
                tab[slot] = (uint16_t)(i + 1);
            }
            if (i == n) {
                d->lookup = tab;
                d->lookup_mask = m - 1;
                d->lookup_shift = shift;
                return;
            }
        }
        free(tab);
    }
}

/* ---- VM probes ---- */

static inline int record_fast_receiver(Bender x) {
    return !RECORD_FAST_DISABLED && bender_checktype(x, BENDER_ABSTRACT);
}

/* Typed vectors keep their probe (bender_tvec_fast_get); the record test
 * reads the discriminator word only, one load next to the abstract head. */
int bender_abstract_fast_get(Bender x, Bender key, Bender *out) {
    if (record_fast_receiver(x)) {
        void *p = bender_unwrap_abstract(x);
        if (bender_abstract_is_record(p)) return bender_record_fast_load(p, key, out);
    }
    return bender_tvec_fast_get(x, key, out);
}

int bender_abstract_fast_put(Bender x, Bender key, Bender value) {
    if (record_fast_receiver(x)) {
        void *p = bender_unwrap_abstract(x);
        if (bender_abstract_is_record(p)) return bender_record_fast_store(p, key, value);
    }
    return bender_tvec_fast_put(x, key, value);
}

int bender_record_fast_call(Bender x, Bender key, Bender *out) {
    if (!record_fast_receiver(x)) return 0;
    return bender_record_fast_load(bender_unwrap_abstract(x), key, out);
}

/* ---- native N1 probes (tools/loop-executor-record.ben) ---- */

BENDER_API int bender_record_native_get(Bender x, Bender key, Bender *out) {
    if (!record_fast_receiver(x)) return 0;
    return bender_record_fast_load(bender_unwrap_abstract(x), key, out);
}

BENDER_API int bender_record_native_put(Bender x, Bender key, Bender value) {
    if (!record_fast_receiver(x)) return 0;
    return bender_record_fast_store(bender_unwrap_abstract(x), key, value);
}

/* ---- native positional construction (tools/native-gen-frame.ben) ---- */

/* `(Name a b ...)` in function-level native code. Admit returns the
 * descriptor when the VM's call (record_type_call -> bender_record_new)
 * cannot raise: the callee is a record type object, the arity is exact and
 * every numeric field accepts its argument (the same scratch store
 * bender_record_new validates with). NULL otherwise, and nothing happened:
 * the caller exits to the VM, which raises with its own message and stack.
 * New then builds the record exactly as the VM would. */
BENDER_API const void *bender_record_native_ctor_admit(Bender callee, int32_t argc,
        const Bender *argv) {
    if (RECORD_FAST_DISABLED || !bender_checktype(callee, BENDER_ABSTRACT)) return NULL;
    const BenderRecordType *d = bender_record_type_unwrap(callee);
    if (NULL == d || argc != d->nfields) return NULL;
    if (d->nrefs != d->nfields) {
        for (int32_t i = 0; i < d->nfields; i++) {
            if (d->kinds[i] == BENDER_RECORD_KIND_VALUE) continue;
            union { uint64_t u; double f; } scratch;
            if (num_kind_store(d->kinds[i], &scratch, 0, argv[i])) return NULL;
        }
    }
    return d;
}

BENDER_API Bender bender_record_native_ctor_new(const void *desc, int32_t argc,
        const Bender *argv) {
    return bender_record_new((const BenderRecordType *) desc, argc, argv);
}
