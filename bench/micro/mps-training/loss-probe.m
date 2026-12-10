/* AI-authored standalone masked training loss probe. */
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>
#include <math.h>
#include <stdio.h>

int main(void) {
    @autoreleasepool {
        if (@available(macOS 13.0, *)) {
            id<MTLDevice> gpu = MTLCreateSystemDefaultDevice();
            if (!gpu || !MPSSupportsMTLDevice(gpu)) return 77;
            id<MTLCommandQueue> queue = [gpu newCommandQueue];
            MPSGraph *g = [MPSGraph new];
            g.options = MPSGraphOptionsNone;
            MPSShape *shape = @[@2, @2];
            MPSGraphTensor *x = [g placeholderWithShape:shape dataType:MPSDataTypeFloat32 name:@"logits"];
            const float labels[] = {0, 1, 1, 0};
            const uint8_t mask[] = {1, 0};
            MPSGraphTensor *y = [g constantWithData:[NSData dataWithBytes:labels length:sizeof(labels)]
                                             shape:shape dataType:MPSDataTypeFloat32];
            MPSGraphTensor *active = [g constantWithData:[NSData dataWithBytes:mask length:sizeof(mask)]
                                                  shape:@[@2,@1] dataType:MPSDataTypeBool];
            MPSGraphTensor *zero = [g constantWithScalar:0 dataType:MPSDataTypeFloat32];
            /* Select before softmax so masked nonfinite logits cannot contaminate it. */
            MPSGraphTensor *safe = [g selectWithPredicateTensor:active truePredicateTensor:x falsePredicateTensor:zero name:nil];
            MPSGraphTensor *masked = [g selectWithPredicateTensor:active truePredicateTensor:y falsePredicateTensor:zero name:nil];
            MPSGraphTensor *loss = [g softMaxCrossEntropyWithSourceTensor:safe labelsTensor:masked axis:1
                                                         reductionType:MPSGraphLossReductionTypeSum name:nil];
            MPSGraphTensor *prob = [g softMaxWithTensor:safe axis:1 name:nil];
            MPSGraphTensor *delta = [g subtractionWithPrimaryTensor:prob secondaryTensor:y name:nil];
            MPSGraphTensor *dx = [g selectWithPredicateTensor:active truePredicateTensor:delta falsePredicateTensor:zero name:nil];
            if (!dx) return 1;
            MPSGraphCompilationDescriptor *policy = [MPSGraphCompilationDescriptor new];
            policy.optimizationLevel = MPSGraphOptimizationLevel0;
            policy.waitForCompilationCompletion = YES;
            MPSGraphShapedType *type = [[MPSGraphShapedType alloc] initWithShape:shape dataType:MPSDataTypeFloat32];
            MPSGraphExecutable *exe = [g compileWithDevice:[MPSGraphDevice deviceWithMTLDevice:gpu]
                feeds:@{x:type} targetTensors:@[loss,dx] targetOperations:nil compilationDescriptor:policy];
            NSUInteger li = [exe.targetTensors indexOfObjectIdenticalTo:loss];
            NSUInteger di = [exe.targetTensors indexOfObjectIdenticalTo:dx];
            if (!exe || li > 1 || di > 1 || li == di || !queue) return 1;
            const float input[] = {1000,1001,INFINITY,-INFINITY};
            id<MTLBuffer> source = [gpu newBufferWithBytes:input length:sizeof(input) options:MTLResourceStorageModeShared];
            if (!source) return 1;
            MPSGraphTensorData *feed = [[MPSGraphTensorData alloc] initWithMTLBuffer:source shape:shape dataType:MPSDataTypeFloat32];
            NSArray<MPSGraphTensorData *> *values = [exe runWithMTLCommandQueue:queue inputsArray:@[feed] resultsArray:nil executionDescriptor:nil];
            if (values.count != 2) return 1;
            float result, grad[4];
            [values[li].mpsndarray readBytes:&result strideBytes:nil];
            [values[di].mpsndarray readBytes:grad strideBytes:nil];
            float p = 1.0f / (1.0f + expf(1.0f));
            if (!(fabsf(result - log1pf(expf(-1))) < 2e-6f && fabsf(grad[0] - p) < 2e-6f &&
                  fabsf(grad[1] + p) < 2e-6f && grad[2] == 0 && grad[3] == 0)) {
                fprintf(stderr,"loss %g gradient %g %g %g %g\n",result,grad[0],grad[1],grad[2],grad[3]);
                return 1;
            }
            printf("PASS: MPSGraph loss %.8g and gradient [%.8g %.8g %g %g]\n",result,grad[0],grad[1],grad[2],grad[3]);
            return 0;
        }
        return 77;
    }
}
