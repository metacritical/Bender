/* AI-authored tiny OS feasibility probe. This is not a VM or benchmark. */
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <libkern/OSCacheControl.h>
int main(int argc, char **argv) {
    if (argc > 1) {
        void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        if (!h) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
        int (*f)(void) = (int (*)(void))dlsym(h, "probe_answer");
        if (!f) return 2;
        printf("dlopen answer=%d\n", f()); dlclose(h); return 0;
    }
    unsigned code[] = {0x52800540, 0xd65f03c0}; /* mov w0,#42; ret */
    void *p = mmap(NULL, 16384, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    if (p == MAP_FAILED) { printf("MAP_JIT failed: %s\n", strerror(errno)); return 3; }
    printf("MAP_JIT succeeded; write-protect supported=%d\n", pthread_jit_write_protect_supported_np());
    pthread_jit_write_protect_np(0); memcpy(p, code, sizeof code);
    sys_icache_invalidate(p, sizeof code); pthread_jit_write_protect_np(1);
    printf("MAP_JIT answer=%d\n", ((int (*)(void))p)());
    munmap(p, 16384); return 0;
}
