/* AI-authored interface for the local-only private ANE prototype. */
#ifndef BENDER_LINALG_ANE_H
#define BENDER_LINALG_ANE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { BENDER_ANE_DIM_MAX = 2048, BENDER_ANE_CACHE_MAX = 8, BENDER_ANE_ATTEMPTS_MAX = 16 };

typedef enum {
    BENDER_ANE_OK = 0,
    BENDER_ANE_ARGUMENT, BENDER_ANE_BUSY, BENDER_ANE_FORK, BENDER_ANE_UNAVAILABLE,
    BENDER_ANE_ABI, BENDER_ANE_LIMIT, BENDER_ANE_MODEL, BENDER_ANE_TEMPFILE,
    BENDER_ANE_COMPILE, BENDER_ANE_LOAD, BENDER_ANE_SURFACE, BENDER_ANE_REQUEST,
    BENDER_ANE_EVALUATE, BENDER_ANE_OUTPUT, BENDER_ANE_EXCEPTION
} BenderANEStatus;

typedef struct {
    BenderANEStatus status;
    char message[384];
} BenderANEError;

typedef struct {
    bool framework_present;
    bool api_compatible;
    unsigned cached_models;
    unsigned compile_attempts;
    uint64_t successful_evaluations;
    uint64_t completed_matmuls;
} BenderANEInfo;

/* The explicit probe can load the framework; it never compiles or evaluates.
 * The snapshot is initialized on error, too. Neither attests hardware use. */
BenderANEStatus bender_ane_info(BenderANEInfo *info, BenderANEError *error);

/* Synchronous row-major f32 buffers with fp16 MIL computation. Exact element
 * counts are required; output is unspecified on failure. No pointers are
 * retained after return. Callers must keep inputs live and stable for the call. */
BenderANEStatus bender_ane_matmul(const float *a, size_t a_count, const float *b, size_t b_count,
                                 float *out, size_t out_count,
                                 size_t rows, size_t inner, size_t columns, BenderANEError *error);

#endif
