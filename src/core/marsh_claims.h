/* AI-authored: transit references taken by unsafe marshaling. */
#ifndef BENDER_MARSH_CLAIMS_H
#define BENDER_MARSH_CLAIMS_H

#ifndef BENDER_AMALG
#include <bender.h>
#include "vector.h"
#endif

#define BENDER_MARSHAL_INLINE_CLAIMS 4

typedef struct {
    int32_t count;
    void *first[BENDER_MARSHAL_INLINE_CLAIMS];
    void **more;
} BenderMarshalClaims;

/* Append to a zero-initialized claim list. On failure only claims from this
 * call are rolled back; callers must finish the list before publishing or
 * discarding the buffer. */
void bender_marshal_with_claims(BenderBuffer *buf, Bender x, BenderTable *rreg,
        int flags, BenderMarshalClaims *claims);

#ifdef BENDER_EV
static inline void *bender_marshal_claim_at(const BenderMarshalClaims *claims, int32_t index) {
    return index < BENDER_MARSHAL_INLINE_CLAIMS ? claims->first[index]
        : claims->more[index - BENDER_MARSHAL_INLINE_CLAIMS];
}

static inline void bender_marshal_claim(BenderMarshalClaims *claims, void *abstract) {
    if (claims->count < BENDER_MARSHAL_INLINE_CLAIMS) {
        claims->first[claims->count] = abstract;
    } else {
        bender_v_push(claims->more, abstract);
    }
    claims->count++;
    bender_abstract_incref(abstract);
}
#endif

static inline void bender_marshal_claims_rollback(BenderMarshalClaims *claims, int32_t mark) {
#ifdef BENDER_EV
    while (claims->count > mark) {
        int32_t index = --claims->count;
        bender_abstract_decref(bender_marshal_claim_at(claims, index));
        if (index >= BENDER_MARSHAL_INLINE_CLAIMS) bender_v_pop(claims->more);
    }
#else
    (void) claims;
    (void) mark;
#endif
}

static inline void bender_marshal_claims_finish(BenderMarshalClaims *claims, int commit) {
    if (commit) {
#ifdef BENDER_EV
        for (int32_t i = 0; i < claims->count; i++) {
            bender_abstract_head(bender_marshal_claim_at(claims, i))->exported = 1;
        }
#endif
    } else {
        bender_marshal_claims_rollback(claims, 0);
    }
    bender_v_free(claims->more);
    claims->more = NULL;
    claims->count = 0;
}

#endif
