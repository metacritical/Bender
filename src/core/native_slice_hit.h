/* A borrowed lookup never creates a key. The executor may commit only
 * immediately after checking the hit value, without a safepoint in between.
 * AI-authored by OpenAI GPT-6.3 Astra. */
#ifndef BENDER_NATIVE_SLICE_HIT_H
#define BENDER_NATIVE_SLICE_HIT_H
#include <bender.h>

BENDER_API BenderKV *bender_string_window_hit(BenderTable *, const uint8_t *, int32_t);
int bender_table_plain_own(BenderTable *);
BENDER_API BenderKV *bender_native_slice_hit(BenderFiber *, Bender, Bender, Bender,
        const BenderNativeCode *, uintptr_t);
BENDER_API Bender bender_native_slice_result(Bender, int32_t);
#endif
