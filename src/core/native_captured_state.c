/* AI-authored exact admission for the bounded mutable captured-state leaf. */
#ifndef BENDER_AMALG
#include <bender.h>
#include <string.h>
#include "compile.h"
#include "native_captured_state.h"
#endif

int bender_native_captured_state_matches(const BenderFuncDef *d, const BenderNativeCode *n) {
    static const uint32_t words[14] = {
        67108909, 33554733, 16777738, 50331949, 16908294, 16777517, 16777743,
        67109423, 65835, 67109677, 50397194, 16778029, 50331916, 259
    };
    if (!d || !n || !n->execute || !d->bytecode || !n->words ||
        d->bytecode_length != 14 || n->length != 14 ||
        d->slotcount != 4 || n->slotcount != 4 ||
        d->arity || d->min_arity || d->max_arity ||
        n->arity || n->min_arity || n->max_arity ||
        d->flags != 0x60dc0000 || n->flags != 0x60dc0000 ||
        d->constants_length || n->constants_length || d->defs_length ||
        d->named_args_count || d->environments_length != 1 ||
        !d->environments || d->environments[0] != -1 || !d->sourcemap ||
        !d->source || !d->name ||
        d->symbolmap_length < 0 || (d->symbolmap_length && !d->symbolmap) ||
        !n->region_mask || n->region_mask_words != 1 || n->region_mask[0] != 1 ||
        n->shift_boundary_contract || n->known_capture_mask ||
        memcmp(d->bytecode, words, sizeof words) ||
        memcmp(n->words, words, sizeof words)) return 0;
    return bender_verify_symbolmap(d) == 0;
}
