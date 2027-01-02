/* AI-authored synchronous macOS f32 Metal storage and Metal/MPS GEMM bridge. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>
#import <dispatch/dispatch.h>
#import <AvailabilityMacros.h>

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "linalg_metal.h"
#include "linalg_metal_objects.h"

/* Direct static archive consumers historically link just libbender.a. Keep
 * the framework requirements on the extracted Mach-O member as well as in
 * Make, Meson and the AOT driver. No Clang module cache is needed. */
__asm__(".linker_option \"-framework\",\"Metal\"\n"
        ".linker_option \"-framework\",\"Foundation\"\n"
        ".linker_option \"-framework\",\"MetalPerformanceShaders\"\n"
        ".linker_option \"-lobjc\"\n");

#define BENDER_METAL_TILE 8
#define LINALG_MSL_STRING_(x) #x
#define LINALG_MSL_STRING(x) LINALG_MSL_STRING_(x)
static const char linalg_metal_source[] =
    "#include <metal_stdlib>\n"
     "using namespace metal;\n"
     "#define TILE " LINALG_MSL_STRING(BENDER_METAL_TILE) "u\n"
     "struct Shape { uint m, k, n; };\n"
     "kernel void bender_f32_matmul(device const float *a [[buffer(0)]],\n"
     "    device const float *b [[buffer(1)]], device float *c [[buffer(2)]],\n"
     "    constant Shape &s [[buffer(3)]], uint2 xy [[thread_position_in_grid]],\n"
     "    uint2 local [[thread_position_in_threadgroup]]) {\n"
     "  threadgroup float at[TILE][TILE], bt[TILE][TILE];\n"
     "  float acc = 0.0f;\n"
     "  uint tiles = s.k / TILE + uint(s.k % TILE != 0);\n"
     "  for (uint t = 0; t < tiles; ++t) {\n"
     "    uint base = t * TILE, ka = base + local.x, kb = base + local.y;\n"
     "    at[local.y][local.x] = xy.y < s.m && ka < s.k ? a[xy.y * s.k + ka] : 0.0f;\n"
     "    bt[local.y][local.x] = xy.x < s.n && kb < s.k ? b[kb * s.n + xy.x] : 0.0f;\n"
     "    threadgroup_barrier(mem_flags::mem_threadgroup);\n"
     "    uint lanes = min(TILE, s.k - base);\n"
     "    for (uint l = 0; l < lanes; ++l) acc = fma(at[local.y][l], bt[l][local.x], acc);\n"
     "    threadgroup_barrier(mem_flags::mem_threadgroup);\n"
     "  }\n"
     "  if (xy.y < s.m && xy.x < s.n) c[xy.y * s.n + xy.x] = acc;\n"
     "}\n";

struct BenderMetalBuffer {
    void *retained_buffer;
    size_t count;
};

/* Immutable after dispatch_once. The default device, queue and pipeline are
 * process-wide; buffers are VM-owned. No async callbacks into the VM. */
static id<MTLDevice> linalg_metal_device;
static id<MTLCommandQueue> linalg_metal_queue;
static id<MTLComputePipelineState> linalg_metal_pipeline;
static BenderMetalInfo linalg_metal_info;
static BenderMetalError linalg_metal_storage_error;
static BenderMetalError linalg_metal_pipeline_error;
static _Atomic uint64_t linalg_metal_completed_matmuls;
static _Atomic uint64_t linalg_mps_completed_matmuls;

static void metal_error(BenderMetalError *error, const char *message) {
    if (error) {
        snprintf(error->message, sizeof(error->message), "%s", message);
        error->capability_missing = 0;
    }
}

static void metal_ns_error(BenderMetalError *error, const char *prefix, NSError *detail) {
    if (error) {
        error->capability_missing = 0;
        const char *desc = detail.localizedDescription.UTF8String;
        snprintf(error->message, sizeof(error->message), "%s%s%s", prefix,
                 desc ? ": " : "", desc ? desc : "");
    }
}

/* Buffer allocation and blits must not depend on whether MSL can compile. */
static int metal_storage_ready(BenderMetalError *error) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        @autoreleasepool {
            if (@available(macOS 10.14, *)) {
                id<MTLDevice> device = MTLCreateSystemDefaultDevice();
                if (!device) {
                    metal_error(&linalg_metal_storage_error, "Metal has no system default device");
                    linalg_metal_storage_error.capability_missing = 1;
                    return;
                }
                id<MTLCommandQueue> queue = [device newCommandQueue];
                if (!queue) {
                    metal_error(&linalg_metal_storage_error, "Metal could not create a command queue");
                    return;
                }
                const char *name = device.name.UTF8String;
                snprintf(linalg_metal_info.name, sizeof(linalg_metal_info.name), "%s", name ? name : "Metal");
                linalg_metal_info.registry_id = device.registryID;
                linalg_metal_info.max_buffer_length = device.maxBufferLength;
                if (@available(macOS 10.15, *)) linalg_metal_info.unified_memory = device.hasUnifiedMemory;
                linalg_metal_device = device;
                linalg_metal_queue = queue;
            } else {
                metal_error(&linalg_metal_storage_error, "Metal f32 backend requires macOS 10.14 or newer");
                linalg_metal_storage_error.capability_missing = 1;
            }
        }
    });
    if (!linalg_metal_queue) {
        if (error) *error = linalg_metal_storage_error;
        return 0;
    }
    metal_error(error, "");
    return 1;
}

static int metal_pipeline_ready(BenderMetalError *error) {
    if (!metal_storage_ready(error)) return 0;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        @autoreleasepool {
            NSError *detail = nil;
            MTLCompileOptions *options = [MTLCompileOptions new];
#if MAC_OS_X_VERSION_MAX_ALLOWED >= 150000
            if (@available(macOS 15.0, *)) {
                options.mathMode = MTLMathModeSafe;
            } else
#endif
            {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
                options.fastMathEnabled = NO;
#pragma clang diagnostic pop
            }
            id<MTLLibrary> library = [linalg_metal_device newLibraryWithSource:metal_string(linalg_metal_source)
                                                                      options:options error:&detail];
            if (!library) {
                metal_ns_error(&linalg_metal_pipeline_error, "Metal could not compile the f32 shader", detail);
                return;
            }
            id<MTLFunction> function = [library newFunctionWithName:metal_string("bender_f32_matmul")];
            if (!function) {
                metal_error(&linalg_metal_pipeline_error, "Metal f32 shader entry point was not found");
                return;
            }
            detail = nil;
            id<MTLComputePipelineState> pipeline = [linalg_metal_device newComputePipelineStateWithFunction:function
                                                                                                  error:&detail];
            if (!pipeline || pipeline.maxTotalThreadsPerThreadgroup < BENDER_METAL_TILE * BENDER_METAL_TILE) {
                metal_ns_error(&linalg_metal_pipeline_error, "Metal could not create the f32 compute pipeline", detail);
                return;
            }
            linalg_metal_pipeline = pipeline;
        }
    });
    if (!linalg_metal_pipeline) {
        if (error) *error = linalg_metal_pipeline_error;
        return 0;
    }
    return 1;
}

static int mps_ready(BenderMetalError *error) {
    if (!metal_storage_ready(error)) return 0;
    if (@available(macOS 10.13, *)) {
        if (MPSSupportsMTLDevice(linalg_metal_device)) return 1;
        metal_error(error, "MPS does not support the system default Metal device");
    } else {
        metal_error(error, "MPS matrix multiplication is unavailable on this OS");
    }
    if (error) error->capability_missing = 1;
    return 0;
}

int bender_metal_info(BenderMetalInfo *out, BenderMetalError *error) {
    if (!metal_pipeline_ready(error)) return 0;
    if (out) {
        *out = linalg_metal_info;
        out->completed_matmuls = atomic_load_explicit(&linalg_metal_completed_matmuls, memory_order_relaxed);
    }
    return 1;
}

int bender_mps_info(BenderMetalInfo *out, BenderMetalError *error) {
    if (!mps_ready(error)) return 0;
    if (out) {
        *out = linalg_metal_info;
        out->completed_matmuls = atomic_load_explicit(&linalg_mps_completed_matmuls, memory_order_relaxed);
    }
    return 1;
}

static int metal_byte_count(size_t count, size_t *bytes, BenderMetalError *error) {
    if (count > UINT32_MAX || count > SIZE_MAX / sizeof(float) ||
            count > linalg_metal_info.max_buffer_length / sizeof(float)) {
        metal_error(error, "f32 buffer exceeds Metal bounds");
        return 0;
    }
    *bytes = count * sizeof(float);
    return 1;
}

static id<MTLBuffer> metal_native_buffer(size_t bytes, MTLResourceOptions storage, BenderMetalError *error) {
    id<MTLBuffer> buffer = [linalg_metal_device newBufferWithLength:bytes ? bytes : sizeof(float)
                                                           options:storage];
    if (!buffer) metal_error(error, "Metal could not allocate a buffer");
    return buffer;
}

static BenderMetalBuffer *metal_keep(id<MTLBuffer> buffer, size_t count, BenderMetalError *error) {
    BenderMetalBuffer *owned = malloc(sizeof(*owned));
    if (!owned) {
        metal_error(error, "could not allocate Metal buffer owner");
        return NULL;
    }
    owned->retained_buffer = (void *)CFBridgingRetain(buffer);
    owned->count = count;
    return owned;
}

void bender_metal_release(BenderMetalBuffer *buf) {
    if (buf) {
        CFRelease(buf->retained_buffer);
        free(buf);
    }
}

static int metal_completed(id<MTLCommandBuffer> command, BenderMetalError *error) {
    [command commit];
    [command waitUntilCompleted];
    if (command.status == MTLCommandBufferStatusCompleted) return 1;
    metal_ns_error(error, "Metal command did not complete successfully", command.error);
    return 0;
}

static int metal_copy(id<MTLBuffer> src, size_t offset, id<MTLBuffer> dst,
                      size_t bytes, BenderMetalError *error) {
    id<MTLCommandBuffer> command = [linalg_metal_queue commandBuffer];
    id<MTLBlitCommandEncoder> encoder = [command blitCommandEncoder];
    if (!encoder) {
        metal_error(error, "Metal could not create a blit encoder");
        return 0;
    }
    [encoder copyFromBuffer:src sourceOffset:offset toBuffer:dst destinationOffset:0 size:bytes];
    [encoder endEncoding];
    return metal_completed(command, error);
}

BenderMetalBuffer *bender_metal_upload(const void *src, size_t count, BenderMetalError *error) {
    @autoreleasepool {
        size_t bytes;
        if (!metal_storage_ready(error) || !metal_byte_count(count, &bytes, error)) return NULL;
        if (bytes && !src) {
            metal_error(error, "Metal upload requires a host source");
            return NULL;
        }
        id<MTLBuffer> dst = metal_native_buffer(bytes, MTLResourceStorageModePrivate, error);
        if (!dst) return NULL;
        if (bytes) {
            id<MTLBuffer> staging = metal_native_buffer(bytes, MTLResourceStorageModeShared, error);
            if (!staging) return NULL;
            if (!staging.contents) {
                metal_error(error, "Metal upload staging is not host-visible");
                return NULL;
            }
            memcpy(staging.contents, src, bytes);
            if (!metal_copy(staging, 0, dst, bytes, error)) return NULL;
        }
        return metal_keep(dst, count, error);
    }
}

int bender_metal_readback(const BenderMetalBuffer *buf, void *dst, size_t count,
                          BenderMetalError *error) {
    if (!buf || count != buf->count) {
        metal_error(error, "Metal readback size does not match the buffer");
        return 0;
    }
    return bender_metal_readback_range(buf, dst, 0, count, error);
}

int bender_metal_readback_range(const BenderMetalBuffer *buf, void *dst, size_t start,
                                size_t count, BenderMetalError *error) {
    @autoreleasepool {
        if (!buf || start > buf->count || count > buf->count - start || (count && !dst)) {
            metal_error(error, "Metal readback range exceeds the buffer or host destination is null");
            return 0;
        }
        /* Both values are bounded by the validated allocation's element count. */
        size_t bytes;
        if (!metal_storage_ready(error) || !metal_byte_count(count, &bytes, error)) return 0;
        if (!bytes) return 1;
        id<MTLBuffer> staging = metal_native_buffer(bytes, MTLResourceStorageModeShared, error);
        if (!staging) return 0;
        if (!staging.contents) {
            metal_error(error, "Metal readback staging is not host-visible");
            return 0;
        }
        if (!metal_copy((__bridge id<MTLBuffer>)buf->retained_buffer, start * sizeof(float),
                        staging, bytes, error)) return 0;
        memcpy(dst, staging.contents, bytes);
        return 1;
    }
}

BenderMetalBuffer *bender_metal_copy_range(const BenderMetalBuffer *buf, size_t start,
                                         size_t count, BenderMetalError *error) {
    @autoreleasepool {
        if (!buf || start > buf->count || count > buf->count - start) {
            metal_error(error, "Metal copy range exceeds the buffer");
            return NULL;
        }
        size_t bytes;
        if (!metal_storage_ready(error) || !metal_byte_count(count, &bytes, error)) return NULL;
        id<MTLBuffer> dst = metal_native_buffer(bytes, MTLResourceStorageModePrivate, error);
        if (!dst) return NULL;
        /* The owner's element count bounds the source offset in bytes. */
        if (bytes && !metal_copy((__bridge id<MTLBuffer>)buf->retained_buffer,
                                 start * sizeof(float), dst, bytes, error)) return NULL;
        return metal_keep(dst, count, error);
    }
}

BenderMetalBuffer *bender_metal_copy_rows(const BenderMetalBuffer *buf, size_t start,
                                        size_t rows, size_t cols, size_t pitch,
                                        BenderMetalError *error) {
    @autoreleasepool {
        if (!buf || !rows || rows > BENDER_METAL_COPY_MAX_ROWS || !cols || pitch < cols ||
                start > buf->count || cols > buf->count - start ||
                rows - 1 > (buf->count - start - cols) / pitch) {
            metal_error(error, "Metal row copy has invalid dimensions or exceeds the buffer");
            return NULL;
        }
        /* Disjoint source rows and the last-row bound also bound rows*cols. */
        size_t count = rows * cols, bytes;
        if (!metal_storage_ready(error) || !metal_byte_count(count, &bytes, error)) return NULL;
        id<MTLBuffer> src = (__bridge id<MTLBuffer>)buf->retained_buffer;
        id<MTLBuffer> dst = metal_native_buffer(bytes, MTLResourceStorageModePrivate, error);
        if (!dst) return NULL;
        id<MTLCommandBuffer> command = [linalg_metal_queue commandBuffer];
        id<MTLBlitCommandEncoder> encoder = [command blitCommandEncoder];
        if (!encoder) {
            metal_error(error, "Metal could not create a row copy encoder");
            return NULL;
        }
        for (size_t row = 0; row < rows; row++) {
            [encoder copyFromBuffer:src sourceOffset:(start + row * pitch) * sizeof(float)
                           toBuffer:dst destinationOffset:row * cols * sizeof(float)
                                size:cols * sizeof(float)];
        }
        [encoder endEncoding];
        if (!metal_completed(command, error)) return NULL;
        return metal_keep(dst, count, error);
    }
}

static int metal_zero(id<MTLBuffer> buffer, size_t bytes, BenderMetalError *error) {
    id<MTLCommandBuffer> command = [linalg_metal_queue commandBuffer];
    id<MTLBlitCommandEncoder> encoder = [command blitCommandEncoder];
    if (!encoder) {
        metal_error(error, "Metal could not create a zero-fill encoder");
        return 0;
    }
    [encoder fillBuffer:buffer range:NSMakeRange(0, bytes) value:0];
    [encoder endEncoding];
    return metal_completed(command, error);
}

static int metal_encode(id<MTLCommandBuffer> command, id<MTLBuffer> a, id<MTLBuffer> b,
                        id<MTLBuffer> c, uint32_t m, uint32_t k, uint32_t n, BenderMetalError *error) {
    command.label = metal_string("Bender f32 matmul");
    id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
    if (!encoder) {
        metal_error(error, "Metal could not create a compute encoder");
        return 0;
    }
    const uint32_t shape[] = {m, k, n};
    const NSUInteger tile = BENDER_METAL_TILE;
    [encoder setComputePipelineState:linalg_metal_pipeline];
    [encoder setBuffer:a offset:0 atIndex:0];
    [encoder setBuffer:b offset:0 atIndex:1];
    [encoder setBuffer:c offset:0 atIndex:2];
    [encoder setBytes:shape length:sizeof(shape) atIndex:3];
    [encoder dispatchThreadgroups:MTLSizeMake((n - 1) / tile + 1, (m - 1) / tile + 1, 1)
            threadsPerThreadgroup:MTLSizeMake(tile, tile, 1)];
    [encoder endEncoding];
    return 1;
}

API_AVAILABLE(macos(10.13))
static MPSMatrix *mps_packed_matrix(id<MTLBuffer> buffer, uint32_t rows, uint32_t cols) {
    /* This initializer uses byte offset zero. Match the real allocation's
     * packed row stride, not the SDK's optional padded recommendation. */
    MPSMatrixDescriptor *desc = [MPSMatrixDescriptor matrixDescriptorWithRows:rows columns:cols
                                       rowBytes:(NSUInteger)cols * sizeof(float) dataType:MPSDataTypeFloat32];
    return desc ? [[MPSMatrix alloc] initWithBuffer:buffer descriptor:desc] : nil;
}

static int mps_encode(id<MTLCommandBuffer> command, id<MTLBuffer> a, id<MTLBuffer> b,
                      id<MTLBuffer> c, uint32_t m, uint32_t k, uint32_t n, BenderMetalError *error) {
    if (@available(macOS 10.13, *)) {
        @try {
            MPSMatrix *left = mps_packed_matrix(a, m, k);
            MPSMatrix *right = mps_packed_matrix(b, k, n);
            MPSMatrix *result = mps_packed_matrix(c, m, n);
            MPSMatrixMultiplication *op = [[MPSMatrixMultiplication alloc] initWithDevice:linalg_metal_device
                transposeLeft:NO transposeRight:NO resultRows:m resultColumns:n interiorColumns:k alpha:1.0 beta:0.0];
            if (!left || !right || !result || !op) {
                metal_error(error, "MPS could not create f32 matrix multiplication objects");
                return 0;
            }
            command.label = metal_string("Bender MPS f32 matrix multiplication");
            [op encodeToCommandBuffer:command leftMatrix:left rightMatrix:right resultMatrix:result];
            return 1;
        } @catch (id caught) {
            NSException *exception = metal_exception(caught);
            if (!exception) @throw;
            if (error) {
                const char *reason = exception.reason.UTF8String;
                error->capability_missing = 0;
                snprintf(error->message, sizeof(error->message), "MPS could not encode f32 matmul: %s",
                         reason ? reason : "Objective-C exception");
            }
            return 0;
        }
    }
    metal_error(error, "MPS matrix multiplication is unavailable on this OS");
    if (error) error->capability_missing = 1;
    return 0;
}

static BenderMetalBuffer *metal_matmul(const BenderMetalBuffer *a, const BenderMetalBuffer *b,
                                     uint32_t m, uint32_t k, uint32_t n, int mps,
                                     BenderMetalCompletion *completion, BenderMetalError *error) {
    if (completion) *completion = BENDER_METAL_NO_COMMAND;
    @autoreleasepool {
        uint64_t ac = (uint64_t)m * k, bc = (uint64_t)k * n, cc = (uint64_t)m * n;
        size_t bytes;
        if (!(mps ? mps_ready(error) : metal_pipeline_ready(error))) return NULL;
        /* Zero-offset packed prefixes may share larger allocations. */
        if (!a || !b || a->count < ac || b->count < bc) {
            metal_error(error, "Metal matmul dimensions exceed the f32 input buffer lengths");
            return NULL;
        }
        if (cc > SIZE_MAX) {
            metal_error(error, "Metal matmul output extent overflows size_t");
            return NULL;
        }
        if (!metal_byte_count((size_t)cc, &bytes, error)) return NULL;
        id<MTLBuffer> dst = metal_native_buffer(bytes, MTLResourceStorageModePrivate, error);
        if (!dst) return NULL;
        if (!bytes) return metal_keep(dst, 0, error);
        if (!k) {
            if (!metal_zero(dst, bytes, error)) return NULL;
            if (completion) *completion = BENDER_METAL_BLIT_COMPLETED;
            return metal_keep(dst, (size_t)cc, error);
        }
        id<MTLCommandBuffer> command = [linalg_metal_queue commandBuffer];
        if (!command) {
            metal_error(error, "Metal could not create a compute command buffer");
            return NULL;
        }
        id<MTLBuffer> left = (__bridge id<MTLBuffer>)a->retained_buffer;
        id<MTLBuffer> right = (__bridge id<MTLBuffer>)b->retained_buffer;
        if (!(mps ? mps_encode(command, left, right, dst, m, k, n, error)
                  : metal_encode(command, left, right, dst, m, k, n, error))) return NULL;
        if (!metal_completed(command, error)) return NULL;
        atomic_fetch_add_explicit(mps ? &linalg_mps_completed_matmuls : &linalg_metal_completed_matmuls,
                                  1, memory_order_relaxed);
        if (completion) *completion = mps ? BENDER_MPS_COMPUTE_COMPLETED : BENDER_METAL_COMPUTE_COMPLETED;
        return metal_keep(dst, (size_t)cc, error);
    }
}

BenderMetalBuffer *bender_metal_matmul(const BenderMetalBuffer *a, const BenderMetalBuffer *b,
                                       uint32_t m, uint32_t k, uint32_t n,
                                       BenderMetalCompletion *completion, BenderMetalError *error) {
    return metal_matmul(a, b, m, k, n, 0, completion, error);
}

BenderMetalBuffer *bender_mps_matmul(const BenderMetalBuffer *a, const BenderMetalBuffer *b,
                                     uint32_t m, uint32_t k, uint32_t n,
                                     BenderMetalCompletion *completion, BenderMetalError *error) {
    return metal_matmul(a, b, m, k, n, 1, completion, error);
}

#include "linalg_mps_plan.inc"

#include "linalg_mps_training_ops.inc"
#include "linalg_mps_training_graph.inc"
