/* AI-authored probe for explicit executable specialization and buffer chaining. */
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>
#include <math.h>
#include <stdio.h>

static int finish(id<MTLCommandBuffer> command) {
    if (!command) return 0;
    [command commit];
    [command waitUntilCompleted];
    if (command.status == MTLCommandBufferStatusCompleted) return 1;
    NSLog(@"GPU command failed: %@", command.error);
    return 0;
}

static int copy(id<MTLCommandQueue> queue, id<MTLBuffer> src, id<MTLBuffer> dst) {
    id<MTLCommandBuffer> command = [queue commandBuffer];
    id<MTLBlitCommandEncoder> encoder = [command blitCommandEncoder];
    if (!encoder) return 0;
    [encoder copyFromBuffer:src sourceOffset:0 toBuffer:dst destinationOffset:0 size:src.length];
    [encoder endEncoding];
    return finish(command);
}

static int test_norm(id<MTLDevice> gpu) {
    id<MTLCommandQueue> queue = [gpu newCommandQueue];
    MPSGraph *graph = [MPSGraph new];
    MPSGraphDevice *device = [MPSGraphDevice deviceWithMTLDevice:gpu];
    MPSGraphCompilationDescriptor *policy = [MPSGraphCompilationDescriptor new];
    policy.optimizationLevel = MPSGraphOptimizationLevel0;
    policy.waitForCompilationCompletion = YES;
    MPSShape *shape = @[@2, @2];
    MPSGraphTensor *x = [graph placeholderWithShape:shape dataType:MPSDataTypeFloat32 name:@"input"];
    MPSGraphTensor *r = [graph placeholderWithShape:shape dataType:MPSDataTypeFloat32 name:@"residual"];
    MPSGraphTensor *mean = [graph meanOfTensor:[graph squareWithTensor:x name:nil] axes:@[@1] name:nil];
    MPSGraphTensor *eps = [graph constantWithScalar:0.25 dataType:MPSDataTypeFloat32];
    MPSGraphTensor *sum = [graph additionWithPrimaryTensor:mean secondaryTensor:eps name:nil];
    MPSGraphTensor *root = [graph squareRootWithTensor:sum name:nil];
    MPSGraphTensor *y = [graph divisionWithPrimaryTensor:x secondaryTensor:root name:nil];
    MPSGraphTensor *z = [graph additionWithPrimaryTensor:y secondaryTensor:r name:nil];
    MPSGraphShapedType *type = [[MPSGraphShapedType alloc] initWithShape:shape dataType:MPSDataTypeFloat32];
    MPSGraphExecutable *program = [graph compileWithDevice:device feeds:@{x:type,r:type} targetTensors:@[y,z]
                                         targetOperations:nil compilationDescriptor:policy];
    if (!program || program.feedTensors.count != 2 || program.targetTensors.count != 2) return 1;
    NSUInteger xi = [program.feedTensors indexOfObjectIdenticalTo:x];
    NSUInteger ri = [program.feedTensors indexOfObjectIdenticalTo:r];
    NSUInteger yi = [program.targetTensors indexOfObjectIdenticalTo:y];
    NSUInteger zi = [program.targetTensors indexOfObjectIdenticalTo:z];
    if (xi > 1 || ri > 1 || xi == ri || yi > 1 || zi > 1 || yi == zi) return 1;
    const float source[] = {1, -3, 0, 0};
    id<MTLBuffer> stage = [gpu newBufferWithBytes:source length:sizeof(source) options:MTLResourceStorageModeShared];
    id<MTLBuffer> resident = [gpu newBufferWithLength:sizeof(source) options:MTLResourceStorageModePrivate];
    const float bias[] = {4, 2, 8, -1};
    id<MTLBuffer> bias_stage = [gpu newBufferWithBytes:bias length:sizeof(bias) options:MTLResourceStorageModeShared];
    id<MTLBuffer> residual = [gpu newBufferWithLength:sizeof(bias) options:MTLResourceStorageModePrivate];
    if (!stage || !resident || !bias_stage || !residual ||
        !copy(queue, stage, resident) || !copy(queue, bias_stage, residual)) return 1;
    MPSGraphExecutableExecutionDescriptor *execution = [MPSGraphExecutableExecutionDescriptor new];
    for (int i = 0; i < 2; ++i) {
        id<MTLBuffer> output = [gpu newBufferWithLength:sizeof(source) options:MTLResourceStorageModePrivate];
        id<MTLBuffer> shifted = [gpu newBufferWithLength:sizeof(source) options:MTLResourceStorageModePrivate];
        if (!output || !shifted) return 1;
        MPSGraphTensorData *bias_feed = [[MPSGraphTensorData alloc] initWithMTLBuffer:residual shape:shape dataType:MPSDataTypeFloat32];
        MPSGraphTensorData *bias_result = [[MPSGraphTensorData alloc] initWithMTLBuffer:shifted shape:shape dataType:MPSDataTypeFloat32];
        MPSGraphTensorData *feed = [[MPSGraphTensorData alloc] initWithMTLBuffer:resident shape:shape dataType:MPSDataTypeFloat32];
        MPSGraphTensorData *result = [[MPSGraphTensorData alloc] initWithMTLBuffer:output shape:shape dataType:MPSDataTypeFloat32];
        MPSCommandBuffer *command = [MPSCommandBuffer commandBufferFromCommandQueue:queue];
        if (!feed || !result || !bias_feed || !bias_result || !command) return 1;
        [program encodeToCommandBuffer:command inputsArray:xi == 0 ? @[feed,bias_feed] : @[bias_feed,feed]
                           resultsArray:yi == 0 ? @[result,bias_result] : @[bias_result,result]
                    executionDescriptor:execution];
        if (!finish(command)) return 1;
        resident = output;
        residual = shifted;
    }
    if (!copy(queue, resident, stage)) return 1;
    const float *actual = stage.contents;
    float expected = 1.0f / sqrtf(5.0f + 0.25f);
    float twice = expected / sqrtf(5.0f * expected * expected + 0.25f);
    if (!(fabsf(actual[0] - twice) < 1e-6f && fabsf(actual[1] + 3 * twice) < 1e-6f &&
          actual[2] == 0 && actual[3] == 0)) return 1;
    if (!copy(queue, residual, bias_stage)) return 1;
    const float *shifted = bias_stage.contents;
    if (!(fabsf(shifted[0] - (4 + expected + twice)) < 1e-6f &&
          fabsf(shifted[1] - (2 - 3 * (expected + twice))) < 1e-6f &&
          shifted[2] == 8 && shifted[3] == -1)) return 1;
    puts("PASS: one compiled Level0 MPSGraph plan, ordered feeds/results, two resident executions");
    return 0;
}

int main(void) {
    @autoreleasepool {
        if (@available(macOS 13.0, *)) {
            id<MTLDevice> gpu = MTLCreateSystemDefaultDevice();
            if (gpu && MPSSupportsMTLDevice(gpu)) return test_norm(gpu);
        }
        return 77;
    }
}
