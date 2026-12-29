/* AI-authored: bounded bulk appends for preallocated growable buffers.
 * SPDX-License-Identifier: MIT */

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "buffer_bulk.h"
#include "util.h"
#endif

#include <string.h>

enum { BUFFER_BULK_FLOAT64_MAX = 4096 };

/* Check everything before touching the buffer or RNG. Never allocate here:
 * realloc could copy arbitrarily more bytes than the append limit. */
static int32_t buffer_bulk_float64_bytes(BenderBuffer *buffer, int32_t n) {
    if (n > BUFFER_BULK_FLOAT64_MAX) {
        bender_panicf("float64 append count exceeds %d", BUFFER_BULK_FLOAT64_MAX);
    }
    if (buffer->gc.flags & BENDER_BUFFER_FLAG_NO_REALLOC) {
        bender_panic("float64 append requires a growable buffer");
    }
    int32_t bytes = n * (int32_t)sizeof(double);
    if (bytes > buffer->capacity - buffer->count) {
        bender_panic("float64 append exceeds preallocated buffer capacity");
    }
    return bytes;
}

BENDER_CORE_FN(cfun_buffer_push_rng_float64,
              "(buffer/push-rng-float64 buf rng n)",
              "Append `n` native-endian binary64 draws from `rng`, in the same order as "
              "`math/rng-uniform`. Returns `buf`. Requires a growable buffer with enough "
              "preallocated capacity and an integer `n` from 0 to 4096. Invalid calls "
              "leave both arguments unchanged. Does not allocate or yield within a valid "
              "call; use a Bender loop for multiple chunks.") {
    bender_fixarity(argc, 3);
    BenderBuffer *buffer = bender_getbuffer(argv, 0);
    BenderRNG *rng = bender_getabstract(argv, 1, &bender_rng_type);
    int32_t n = bender_getnat(argv, 2);
    int32_t bytes = buffer_bulk_float64_bytes(buffer, n);
    if (bytes == 0) return argv[0];

    uint8_t *dst = buffer->data + buffer->count;
    for (int32_t i = 0; i < n; i++, dst += sizeof(double)) {
        double draw = bender_rng_double(rng);
        /* The existing buffer length need not be double-aligned. */
        memcpy(dst, &draw, sizeof(draw));
    }
    buffer->count += bytes;
    return argv[0];
}

BENDER_CORE_FN(cfun_buffer_push_zero_float64,
              "(buffer/push-zero-float64 buf n)",
              "Append `n` native-endian binary64 positive zeros and return `buf`. Requires "
              "a growable buffer with enough preallocated capacity and an integer `n` "
              "from 0 to 4096. Invalid calls leave `buf` unchanged. Does not allocate or "
              "yield within a valid call; use a Bender loop for multiple chunks.") {
    bender_fixarity(argc, 2);
    BenderBuffer *buffer = bender_getbuffer(argv, 0);
    int32_t n = bender_getnat(argv, 1);
    int32_t bytes = buffer_bulk_float64_bytes(buffer, n);
    if (bytes != 0) {
        memset(buffer->data + buffer->count, 0, (size_t)bytes);
        buffer->count += bytes;
    }
    return argv[0];
}

void bender_lib_buffer_bulk(BenderTable *env) {
    const BenderRegExt bulk_cfuns[] = {
        BENDER_CORE_REG("buffer/push-rng-float64", cfun_buffer_push_rng_float64),
        BENDER_CORE_REG("buffer/push-zero-float64", cfun_buffer_push_zero_float64),
        BENDER_REG_END
    };
    bender_core_cfuns_ext(env, NULL, bulk_cfuns);
}
