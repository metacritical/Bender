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
    MPSGraphTensor *mean = [graph meanOfTensor:[graph squareWithTensor:x name:nil] axes:@[@1] name:nil];
    MPSGraphTensor *eps = [graph constantWithScalar:0.25 dataType:MPSDataTypeFloat32];
    MPSGraphTensor *sum = [graph additionWithPrimaryTensor:mean secondaryTensor:eps name:nil];
    MPSGraphTensor *root = [graph squareRootWithTensor:sum name:nil];
    MPSGraphTensor *y = [graph divisionWithPrimaryTensor:x secondaryTensor:root name:nil];
    MPSGraphShapedType *type = [[MPSGraphShapedType alloc] initWithShape:shape dataType:MPSDataTypeFloat32];
    MPSGraphExecutable *program = [graph compileWithDevice:device feeds:@{x:type} targetTensors:@[y]
                                         targetOperations:nil compilationDescriptor:policy];
    if (!program || program.feedTensors.count != 1 || program.targetTensors.count != 1) return 1;
    const float source[] = {1, -3, 0, 0};
    id<MTLBuffer> stage = [gpu newBufferWithBytes:source length:sizeof(source) options:MTLResourceStorageModeShared];
    id<MTLBuffer> resident = [gpu newBufferWithLength:sizeof(source) options:MTLResourceStorageModePrivate];
    if (!stage || !resident || !copy(queue, stage, resident)) return 1;
    MPSGraphExecutableExecutionDescriptor *execution = [MPSGraphExecutableExecutionDescriptor new];
    for (int i = 0; i < 2; ++i) {
        id<MTLBuffer> output = [gpu newBufferWithLength:sizeof(source) options:MTLResourceStorageModePrivate];
        MPSGraphTensorData *feed = [[MPSGraphTensorData alloc] initWithMTLBuffer:resident shape:shape dataType:MPSDataTypeFloat32];
        MPSGraphTensorData *result = [[MPSGraphTensorData alloc] initWithMTLBuffer:output shape:shape dataType:MPSDataTypeFloat32];
        MPSCommandBuffer *command = [MPSCommandBuffer commandBufferFromCommandQueue:queue];
        if (!output || !feed || !result || !command) return 1;
        [program encodeToCommandBuffer:command inputsArray:@[feed] resultsArray:@[result] executionDescriptor:execution];
        if (!finish(command)) return 1;
        resident = output;
    }
    if (!copy(queue, resident, stage)) return 1;
    const float *actual = stage.contents;
    float expected = 1.0f / sqrtf(5.0f + 0.25f);
    expected /= sqrtf(5.0f * expected * expected + 0.25f);
    if (!(fabsf(actual[0] - expected) < 1e-6f && fabsf(actual[1] + 3 * expected) < 1e-6f &&
          actual[2] == 0 && actual[3] == 0)) return 1;
    puts("PASS: one compiled Level0 MPSGraph RMSNorm, two resident executions, one final readback");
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
