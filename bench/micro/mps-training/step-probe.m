/* AI-authored device feasibility probe, not the Bender training entry point. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static MPSGraphTensorData *matrix(id<MTLBuffer> buffer) {
    return [[MPSGraphTensorData alloc] initWithMTLBuffer:buffer shape:@[@1, @1]
                                               dataType:MPSDataTypeFloat32];
}

int main(void) {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device || !MPSSupportsMTLDevice(device)) return 77;
        id<MTLCommandQueue> queue = [device newCommandQueue];
        MPSGraph *graph = [MPSGraph new];
        graph.options = MPSGraphOptionsNone;
        MPSGraphTensor *x = [graph placeholderWithShape:@[@1, @1] dataType:MPSDataTypeFloat32 name:@"x"];
        MPSGraphTensor *w = [graph placeholderWithShape:@[@1, @1] dataType:MPSDataTypeFloat32 name:@"w"];
        MPSGraphTensor *prediction = [graph matrixMultiplicationWithPrimaryTensor:x secondaryTensor:w name:nil];
        MPSGraphTensor *loss = [graph squareWithTensor:prediction name:nil];
        MPSGraphTensor *dw = [graph gradientForPrimaryTensor:loss withTensors:@[w] name:nil][w];
        if (!dw) return 1;
        MPSGraphTensor *lr = [graph constantWithScalar:0.0625 dataType:MPSDataTypeFloat32];
        MPSGraphTensor *delta = [graph multiplicationWithPrimaryTensor:dw secondaryTensor:lr name:nil];
        MPSGraphTensor *updated = [graph subtractionWithPrimaryTensor:w secondaryTensor:delta name:nil];
        const float input = 2.0f, initial = 3.0f;
        id<MTLBuffer> inputs = [device newBufferWithBytes:&input length:sizeof(float) options:MTLResourceStorageModeShared];
        /* A shared staging buffer seeds private storage; neither update reads back. */
        id<MTLBuffer> staging = [device newBufferWithBytes:&initial length:sizeof(float) options:MTLResourceStorageModeShared];
        id<MTLBuffer> state = [device newBufferWithLength:sizeof(float) options:MTLResourceStorageModePrivate];
        id<MTLCommandBuffer> upload = [queue commandBuffer];
        if (!queue || !upload || !staging || !state || !inputs) return 1;
        id<MTLBlitCommandEncoder> seed = [upload blitCommandEncoder];
        [seed copyFromBuffer:staging sourceOffset:0 toBuffer:state destinationOffset:0 size:sizeof(float)];
        [seed endEncoding];
        [upload commit];
        for (int i = 0; i < 2; ++i) {
            MPSCommandBuffer *command = [MPSCommandBuffer commandBufferFromCommandQueue:queue];
            id<MTLBuffer> next = [device newBufferWithLength:sizeof(float) options:MTLResourceStorageModePrivate];
            if (!command || !next) return 1;
            [graph encodeToCommandBuffer:command feeds:@{x: matrix(inputs), w: matrix(state)}
                        targetOperations:nil resultsDictionary:@{updated: matrix(next)} executionDescriptor:nil];
            [command commit];
            [command waitUntilCompleted];
            if (command.status != MTLCommandBufferStatusCompleted) return 1;
            state = next;
        }
        id<MTLCommandBuffer> download = [queue commandBuffer];
        id<MTLBlitCommandEncoder> blit = [download blitCommandEncoder];
        [blit copyFromBuffer:state sourceOffset:0 toBuffer:staging destinationOffset:0 size:sizeof(float)];
        [blit endEncoding];
        [download commit];
        [download waitUntilCompleted];
        float actual = *(const float *)staging.contents;
        if (upload.status != MTLCommandBufferStatusCompleted || download.status != MTLCommandBufferStatusCompleted ||
            !isfinite(actual) || fabsf(actual - 0.75f) > 1e-7f) return 1;
        puts("PASS: MPSGraph matmul, gradient and SGD on private GPU buffers; final w = 0.75");
    }
    return 0;
}
