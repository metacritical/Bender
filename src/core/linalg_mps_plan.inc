/* AI-authored fixed-shape resident executable, included by the Metal bridge. */
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>
#include <math.h>
__asm__(".linker_option \"-framework\",\"MetalPerformanceShadersGraph\"\n");

struct BenderMpsNormPlan {
    void *executable;
    uint32_t rows, width;
    unsigned input_index, norm_index;
};

int bender_mps_plan_available(void) {
    if (@available(macOS 13.0, *)) return mps_ready(NULL);
    return 0;
}

void bender_mps_plan_destroy(BenderMpsNormPlan *plan) {
    if (plan) {
        CFRelease(plan->executable);
        free(plan);
    }
}

BenderMpsNormPlan *bender_mps_plan_compile(uint32_t rows, uint32_t width, float eps,
                                          BenderMetalError *error) {
    @autoreleasepool {
        if (@available(macOS 13.0, *)) {
            uint64_t count = (uint64_t)rows * width;
            size_t bytes;
            if (!rows || !width || count > UINT32_MAX || !isfinite(eps) || eps <= 0) {
                metal_error(error, "invalid MPSGraph normalization dimensions or epsilon");
                return NULL;
            }
            if (!mps_ready(error) || !metal_byte_count((size_t)count, &bytes, error)) return NULL;
            @try {
                MPSGraph *g = [MPSGraph new];
                g.options = MPSGraphOptionsNone;
                MPSShape *shape = @[@(rows), @(width)];
                MPSGraphTensor *x = [g placeholderWithShape:shape dataType:MPSDataTypeFloat32 name:metal_string("input")];
                MPSGraphTensor *r = [g placeholderWithShape:shape dataType:MPSDataTypeFloat32 name:metal_string("residual")];
                MPSGraphTensor *mean = [g meanOfTensor:[g squareWithTensor:x name:nil] axes:@[metal_int(1)] name:nil];
                MPSGraphTensor *epsilon = [g constantWithScalar:eps dataType:MPSDataTypeFloat32];
                MPSGraphTensor *variance = [g additionWithPrimaryTensor:mean secondaryTensor:epsilon name:nil];
                MPSGraphTensor *norm = [g divisionWithPrimaryTensor:x
                    secondaryTensor:[g squareRootWithTensor:variance name:nil] name:nil];
                MPSGraphTensor *sum = [g additionWithPrimaryTensor:norm secondaryTensor:r name:nil];
                MPSGraphCompilationDescriptor *policy = [MPSGraphCompilationDescriptor new];
                policy.optimizationLevel = MPSGraphOptimizationLevel0;
                policy.waitForCompilationCompletion = YES;
                MPSGraphShapedType *type = [[MPSGraphShapedType alloc] initWithShape:shape dataType:MPSDataTypeFloat32];
                MPSGraphExecutable *exe = [g compileWithDevice:[MPSGraphDevice deviceWithMTLDevice:linalg_metal_device]
                    feeds:@{x:type,r:type} targetTensors:@[norm,sum] targetOperations:nil compilationDescriptor:policy];
                NSArray *inputs = exe.feedTensors, *outputs = exe.targetTensors;
                NSUInteger xi = [inputs indexOfObjectIdenticalTo:x], ni = [outputs indexOfObjectIdenticalTo:norm];
                if (inputs.count != 2 || outputs.count != 2 || xi > 1 || ni > 1 ||
                        inputs[1-xi] != r || outputs[1-ni] != sum) {
                    metal_error(error, "unexpected MPSGraph feed or result bindings");
                    return NULL;
                }
                BenderMpsNormPlan *p = malloc(sizeof(*p));
                if (!p) {
                    metal_error(error, "could not allocate MPSGraph plan owner");
                    return NULL;
                }
                *p = (BenderMpsNormPlan){(void *)CFBridgingRetain(exe), rows, width, (unsigned)xi, (unsigned)ni};
                return p;
            } @catch (id caught) {
                NSException *ex = metal_exception(caught);
                if (!ex) @throw;
                metal_error(error, ex.reason.UTF8String ?: "MPSGraph compilation failed");
                return NULL;
            }
        }
        metal_error(error, "MPSGraph plans require macOS 13 or later");
        return NULL;
    }
}

static MPSGraphTensorData *mps_plan_data(id<MTLBuffer> buffer, MPSShape *shape) {
    return [[MPSGraphTensorData alloc] initWithMTLBuffer:buffer shape:shape dataType:MPSDataTypeFloat32];
}

int bender_mps_plan_run(const BenderMpsNormPlan *p, const BenderMetalBuffer *x,
                        const BenderMetalBuffer *r, BenderMetalBuffer **norm,
                        BenderMetalBuffer **sum, BenderMetalError *error) {
    @autoreleasepool {
        if (!p || !x || !r || x->count != r->count || x->count != (uint64_t)p->rows * p->width) {
            metal_error(error, "MPSGraph feed buffer extent mismatch");
            return 0;
        }
        @try {
            size_t bytes = x->count * sizeof(float);
            id<MTLBuffer> a = metal_native_buffer(bytes, MTLResourceStorageModePrivate, error);
            if (!a) return 0;
            id<MTLBuffer> b = metal_native_buffer(bytes, MTLResourceStorageModePrivate, error);
            if (!b) return 0;
            MPSShape *shape = @[@(p->rows), @(p->width)];
            MPSGraphTensorData *fx = mps_plan_data((__bridge id<MTLBuffer>)x->retained_buffer, shape);
            MPSGraphTensorData *fr = mps_plan_data((__bridge id<MTLBuffer>)r->retained_buffer, shape);
            MPSGraphTensorData *oa = mps_plan_data(a, shape), *ob = mps_plan_data(b, shape);
            MPSCommandBuffer *cmd = [MPSCommandBuffer commandBufferFromCommandQueue:linalg_metal_queue];
            if (!fx || !fr || !oa || !ob || !cmd) {
                metal_error(error, "could not bind resident MPSGraph buffers");
                return 0;
            }
            MPSGraphExecutable *exe = (__bridge MPSGraphExecutable *)p->executable;
            MPSGraphExecutableExecutionDescriptor *execution = [MPSGraphExecutableExecutionDescriptor new];
            [exe encodeToCommandBuffer:cmd inputsArray:p->input_index ? @[fr,fx] : @[fx,fr]
                resultsArray:p->norm_index ? @[ob,oa] : @[oa,ob] executionDescriptor:execution];
            if (!metal_completed(cmd, error)) return 0;
            BenderMetalBuffer *na = metal_keep(a, x->count, error);
            if (!na) return 0;
            BenderMetalBuffer *nb = metal_keep(b, x->count, error);
            if (!nb) {
                bender_metal_release(na);
                return 0;
            }
            *norm = na;
            *sum = nb;
            return 1;
        } @catch (id caught) {
            NSException *ex = metal_exception(caught);
            if (!ex) @throw;
            metal_error(error, ex.reason.UTF8String ?: "MPSGraph execution failed");
            return 0;
        }
    }
}
