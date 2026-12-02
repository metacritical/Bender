/* AI-authored macOS backend screen; tensor_ane_matmul is linked from the supplied tensor_rb checkout. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>
#include <Accelerate/Accelerate.h>
#include <math.h>
#include <stdio.h>
#include <time.h>
#include "tensor_ane.h"

static const int n = 1000;
static double now(void) { return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) * 1e-6; }

int main(int argc, const char **argv) {
    @autoreleasepool {
        if (argc != 2) return 2;
        FILE *input = fopen(argv[1],"rb");
        const size_t count = (size_t)n*n, bytes = count*sizeof(float);
        double *ad = malloc(count*sizeof(double)), *bd = malloc(count*sizeof(double)), *ref = malloc(count*sizeof(double));
        float *a = malloc(bytes), *b = malloc(bytes), *c = malloc(bytes);
        if (!input || !ad || !bd || !ref || !a || !b || !c) return 3;
        if (fread(ad,sizeof(double),count,input)!=count || fread(bd,sizeof(double),count,input)!=count) return 4;
        fclose(input);
        for (size_t i=0; i<count; i++) {
            // Bender snapshot is column-major; all backend calls below use row-major.
            size_t src=(i%n)*n+i/n;
            a[i]=(float)ad[src]; b[i]=(float)bd[src];
        }
        for (size_t i=0; i<count; i++) { ad[i]=a[i]; bd[i]=b[i]; }
        cblas_dgemm(CblasRowMajor,CblasNoTrans,CblasNoTrans,n,n,n,1,ad,n,bd,n,0,ref,n);
        double setup=now();
        id<MTLDevice> d=MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> q=[d newCommandQueue];
        id<MTLBuffer> ga=[d newBufferWithBytes:a length:bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> gb=[d newBufferWithBytes:b length:bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> gc=[d newBufferWithLength:bytes options:MTLResourceStorageModeShared];
        MPSMatrixDescriptor *desc=[MPSMatrixDescriptor matrixDescriptorWithRows:n columns:n rowBytes:n*sizeof(float)
                                                                       dataType:MPSDataTypeFloat32];
        MPSMatrix *ma=nil, *mb=nil, *mc=nil;
        MPSMatrixMultiplication *mm=nil;
        if (q && ga && gb && gc && MPSSupportsMTLDevice(d)) {
            ma=[[MPSMatrix alloc] initWithBuffer:ga descriptor:desc];
            mb=[[MPSMatrix alloc] initWithBuffer:gb descriptor:desc];
            mc=[[MPSMatrix alloc] initWithBuffer:gc descriptor:desc];
            mm=[[MPSMatrixMultiplication alloc] initWithDevice:d transposeLeft:NO transposeRight:NO
                                                   resultRows:n resultColumns:n interiorColumns:n alpha:1 beta:0];
        }
        printf("gpu\t%s\t%.6f\n",d?d.name.UTF8String:"unavailable",now()-setup);
        const char *names[]={"accelerate-f32","metal-resident","ane-bridge","metal-copy"};
        int skip[]={0,!mm,0,!mm};
        // First call per path is outside warm samples. Both Metal paths share one kernel.
        for (int block=-1; block<12; block++) {
            for (int j=0; j<4; j++) @autoreleasepool {
                const int order[]={0,1,3,2};
                int arm=(order[j]+(block<0?0:block))%4;
                if (skip[arm]) continue;
                const float *answer=c;
                double t=now();
                if (arm==0) {
                    cblas_sgemm(CblasRowMajor,CblasNoTrans,CblasNoTrans,n,n,n,1,a,n,b,n,0,c,n);
                } else if (arm==2) {
                    const char *err=tensor_ane_matmul(a,b,c,n,n,n);
                    if (err) {
                        printf("refused\t%s\t%s\t%.6f\n",names[arm],err,now()-t);
                        skip[arm]=1; continue;
                    }
                } else {
                    if (arm==3) { memcpy(ga.contents,a,bytes); memcpy(gb.contents,b,bytes); }
                    id<MTLCommandBuffer> cmd=[q commandBuffer];
                    [mm encodeToCommandBuffer:cmd leftMatrix:ma rightMatrix:mb resultMatrix:mc];
                    [cmd commit]; [cmd waitUntilCompleted];
                    if (cmd.status!=MTLCommandBufferStatusCompleted) {
                        fprintf(stderr,"Metal failed: %s\n",cmd.error.localizedDescription.UTF8String); return 5;
                    }
                    if (arm==3) memcpy(c,gc.contents,bytes);
                    else answer=gc.contents;
                }
                double elapsed=now()-t, rel=0,absmax=0;
                for (size_t i=0; i<count; i++) {
                    if (!isfinite(answer[i])) return 6;
                    double err=fabs(answer[i]-ref[i]);
                    rel=fmax(rel,err/fabs(ref[i])); absmax=fmax(absmax,err);
                }
                printf("call\t%d\t%s\t%.6f\t%.9g\t%.9g\n",block,names[arm],elapsed,rel,absmax);
                if (rel>(arm==2?0.02:1e-4)) return 7;
            }
        }
        free(ad); free(bd); free(ref); free(a); free(b); free(c);
    }
    return 0;
}
