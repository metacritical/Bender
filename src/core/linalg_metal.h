/* AI-authored private bridge. No Objective-C or VM objects cross this ABI. */
#ifndef BENDER_LINALG_METAL_H
#define BENDER_LINALG_METAL_H
#include <stddef.h>
#include <stdint.h>

typedef struct BenderMetalBuffer BenderMetalBuffer;
typedef struct {
    char message[384];
    int capability_missing; /* No supported OS, default device or MPS support. */
} BenderMetalError;
typedef struct {
    char name[256];
    uint64_t registry_id;
    uint64_t completed_matmuls;
    size_t max_buffer_length;
    int unified_memory;
} BenderMetalInfo;

typedef enum {
    BENDER_METAL_NO_COMMAND,
    BENDER_METAL_BLIT_COMPLETED,
    BENDER_METAL_COMPUTE_COMPLETED,
    BENDER_MPS_COMPUTE_COMPLETED
} BenderMetalCompletion;

/* Each call is synchronous. A non-NULL buffer has one owning reference;
 * release it once. The buffers are private MTLBuffers, not host mappings. */
int bender_metal_info(BenderMetalInfo *out, BenderMetalError *error);
BenderMetalBuffer *bender_metal_upload(const void *src, size_t count,
                                       BenderMetalError *error);
int bender_metal_readback(const BenderMetalBuffer *buf, void *dst, size_t count,
                          BenderMetalError *error);
/* start and count are in f32 elements; count == 0 permits a null destination. */
int bender_metal_readback_range(const BenderMetalBuffer *buf, void *dst, size_t start,
                                size_t count, BenderMetalError *error);
/* Copy a range into a new private buffer, without host staging. */
BenderMetalBuffer *bender_metal_copy_range(const BenderMetalBuffer *buf, size_t start,
                                         size_t count, BenderMetalError *error);
/* Gather up to 64 nonoverlapping rows in one command. All sizes are f32 elements. */
#define BENDER_METAL_COPY_MAX_ROWS 64
BenderMetalBuffer *bender_metal_copy_rows(const BenderMetalBuffer *buf, size_t start,
                                        size_t rows, size_t cols, size_t pitch,
                                        BenderMetalError *error);
BenderMetalBuffer *bender_metal_matmul(const BenderMetalBuffer *a, const BenderMetalBuffer *b,
                                       uint32_t m, uint32_t k, uint32_t n,
                                       BenderMetalCompletion *completion, BenderMetalError *error);
int bender_mps_info(BenderMetalInfo *out, BenderMetalError *error);
BenderMetalBuffer *bender_mps_matmul(const BenderMetalBuffer *a, const BenderMetalBuffer *b,
                                     uint32_t m, uint32_t k, uint32_t n,
                                     BenderMetalCompletion *completion, BenderMetalError *error);
typedef struct BenderMpsNormPlan BenderMpsNormPlan;
int bender_mps_plan_available(void);
BenderMpsNormPlan *bender_mps_plan_compile(uint32_t rows, uint32_t width, float eps, BenderMetalError *error);
int bender_mps_plan_run(const BenderMpsNormPlan *p, const BenderMetalBuffer *x,
                        const BenderMetalBuffer *r, BenderMetalBuffer **norm,
                        BenderMetalBuffer **sum, BenderMetalError *error);
void bender_mps_plan_destroy(BenderMpsNormPlan *plan);
void bender_metal_release(BenderMetalBuffer *buf);
#endif
