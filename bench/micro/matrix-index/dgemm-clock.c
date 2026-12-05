/* AI-authored timing witness. No allocation, output or symbol lookup inside timed DGEMM. */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
typedef void (*Gemm)(int,int,int,int,int,int,double,const double *,int,
                     const double *,int,double,double *,int);
static Gemm backend;
static uint64_t samples[32];
static int used;

__attribute__((constructor)) static void setup(void) {
    const char *path = getenv("MATRIX_BLAS_BACKEND");
    void *lib = dlopen(path ? path : "/System/Library/Frameworks/Accelerate.framework/Accelerate", RTLD_NOW | RTLD_LOCAL);
    if (!lib || !(backend = (Gemm)dlsym(lib, "cblas_dgemm"))) abort();
}

void cblas_dgemm(int order, int ta, int tb, int m, int n, int k, double alpha,
                 const double *a, int lda, const double *b, int ldb, double beta,
                 double *c, int ldc) {
    if (used == 32 || order != 102 || ta != 111 || tb != 111 || m != 1000 ||
        n != m || k != m || lda != m || ldb != m || ldc != m || alpha != 1 || beta != 0) abort();
    uint64_t t = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
    backend(order,ta,tb,m,n,k,alpha,a,lda,b,ldb,beta,c,ldc);
    samples[used++] = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW)-t;
}

__attribute__((destructor)) static void report(void) {
    for (int i=0; i<used; i++) fprintf(stderr,"blas-ns %llu\n",(unsigned long long)samples[i]);
}
