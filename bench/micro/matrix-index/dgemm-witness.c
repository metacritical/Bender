/* AI-authored single-call, unscored Accelerate forwarding witness for this fixture. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
typedef void (*Dgemm)(int,int,int,int,int,int,double,const double *,int,const double *,
                      int,double,double *,int);

void cblas_dgemm(int layout, int ta, int tb, int m, int n, int k, double alpha,
                 const double *a, int lda, const double *b, int ldb, double beta,
                 double *c, int ldc) {
    static int calls;
    if (calls++ || layout != 102 || ta != 111 || tb != 111 || m != 1000 ||
        n != m || k != m || lda != m || ldb != m || ldc != m ||
        alpha != 1.0 || beta != 0.0) abort();
    const char *path = getenv("MATRIX_BLAS_BACKEND");
    void *lib = dlopen(path ? path : "/System/Library/Frameworks/Accelerate.framework/Accelerate", RTLD_NOW|RTLD_LOCAL);
    if (!lib) abort();
    Dgemm gemm = (Dgemm)dlsym(lib, "cblas_dgemm");
    if (!gemm || gemm == cblas_dgemm) abort();
    const char *dst = getenv("BENDER_MATRIX_DUMP");
    FILE *f = dst ? fopen(dst, "wb") : NULL;
    size_t count = (size_t)m*n;
    if (!f || fwrite(a,sizeof(double),count,f)!=count || fwrite(b,sizeof(double),count,f)!=count) abort();
    /* Check the initialization too, before beta=0 allows BLAS to ignore it. */
    unsigned char zero[sizeof(double)] = {0};
    for (size_t i=0; i<count; i++) if (memcmp(zero,c+i,sizeof(double))) abort();
    gemm(layout,ta,tb,m,n,k,alpha,a,lda,b,ldb,beta,c,ldc);
    if (fwrite(c,sizeof(double),count,f)!=count || fclose(f)) abort();
    dlclose(lib);
}
