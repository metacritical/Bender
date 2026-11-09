/* G1b-4: macOS trim method comparison (docs/internals/
 * g1-arena-implementation-plan.md section 3.5). Standalone: mirrors what
 * arena.c does (PROT_NONE reservation, mprotect commit) without the VM.
 *
 * For each method -- (a) madvise(MADV_FREE_REUSABLE) + MADV_FREE_REUSE before
 * reuse, (b) a MAP_FIXED anonymous replace -- it:
 *  1. commits and touches SIZE bytes, then trims them all, timing the call;
 *  2. reads phys_footprint and resident size right after and after IDLE s;
 *  3. re-touches every page, timing the faults;
 *  4. runs CYCLES trim/reuse cycles over a 64 MiB region trimming every
 *     other unit (the fragmented shape a real heap leaves), then counts the
 *     VM map entries covering the reservation.
 * Build: cc -O2 -o build/bench-gc-arena-trim test/c/bench-gc-arena-trim.c
 * Usage: build/bench-gc-arena-trim [size-MiB=1024] [idle-s=5] [cycles=100] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_vm.h>
#endif

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static void mem(size_t *footprint, size_t *resident) {
    *footprint = *resident = 0;
#ifdef __APPLE__
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (KERN_SUCCESS == task_info(mach_task_self(), TASK_VM_INFO, (task_info_t) &info, &count)) {
        *footprint = (size_t) info.phys_footprint;
        *resident = (size_t) info.resident_size;
    }
#endif
}

/* VM map entries overlapping [base, base+len). */
static int regions(char *base, size_t len) {
    int n = 0;
#ifdef __APPLE__
    mach_vm_address_t addr = (mach_vm_address_t) base;
    while (addr < (mach_vm_address_t) (base + len)) {
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t obj;
        if (KERN_SUCCESS != mach_vm_region(mach_task_self(), &addr, &size, VM_REGION_BASIC_INFO_64,
                                           (vm_region_info_t) &info, &count, &obj)) break;
        if (addr >= (mach_vm_address_t) (base + len)) break;
        n++;
        addr += size;
    }
#else
    (void) base; (void) len;
#endif
    return n;
}

static int trim(int method, char *p, size_t n) {
    if (0 == method) return madvise(p, n, MADV_FREE_REUSABLE);
    return MAP_FAILED == mmap(p, n, PROT_READ | PROT_WRITE,
                              MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) ? -1 : 0;
}

static void reuse(int method, char *p, size_t n) {
    if (0 == method) madvise(p, n, MADV_FREE_REUSE);
}

static void touch(char *p, size_t n, size_t pg) {
    for (size_t i = 0; i < n; i += pg) p[i] = (char) (i >> 12 | 1);
}

int main(int argc, char **argv) {
    size_t size = (size_t) (argc > 1 ? atol(argv[1]) : 1024) << 20;
    int idle = argc > 2 ? atoi(argv[2]) : 5;
    int cycles = argc > 3 ? atoi(argv[3]) : 100;
    size_t pg = (size_t) sysconf(_SC_PAGESIZE);
    const char *names[2] = {"reusable", "fixed"};
    for (int m = 0; m < 2; m++) {
        char *base = mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
        if (MAP_FAILED == base || mprotect(base, size, PROT_READ | PROT_WRITE)) { perror("map"); return 1; }
        size_t f0, r0, f1, r1, f2, r2, f3, r3;
        mem(&f0, &r0);
        touch(base, size, pg);
        mem(&f1, &r1);
        double t = now_ms();
        if (trim(m, base, size)) { perror("trim"); return 1; }
        double trim_ms = now_ms() - t;
        mem(&f2, &r2);
        sleep((unsigned) idle);
        mem(&f3, &r3);
        t = now_ms();
        reuse(m, base, size);
        touch(base, size, pg);
        double retouch_ms = now_ms() - t;
        /* fragmented trim/reuse cycles over 64 MiB, every other unit */
        size_t region = (size_t) 64 << 20;
        if (region > size) region = size;
        double cyc_t = now_ms();
        for (int c = 0; c < cycles; c++) {
            for (size_t off = (size_t) (c & 1) * pg; off < region; off += 2 * pg) trim(m, base + off, pg);
            for (size_t off = (size_t) (c & 1) * pg; off < region; off += 2 * pg) {
                reuse(m, base + off, pg);
                base[off] = 1;
            }
        }
        double cyc_ms = now_ms() - cyc_t;
        int nreg = regions(base, size);
        printf("{:method \"%s\" :size-mib %zu :trim-ms %.2f "
               ":footprint-mib [%zu %zu %zu] :resident-mib [%zu %zu %zu] "
               ":retouch-ms %.1f :cycles %d :cycle-ms %.1f :vm-entries %d}\n",
               names[m], size >> 20, trim_ms,
               (f1 - f0) >> 20, f2 > f0 ? (f2 - f0) >> 20 : 0, f3 > f0 ? (f3 - f0) >> 20 : 0,
               (r1 - r0) >> 20, r2 > r0 ? (r2 - r0) >> 20 : 0, r3 > r0 ? (r3 - r0) >> 20 : 0,
               retouch_ms, cycles, cyc_ms, nreg);
        munmap(base, size);
    }
    return 0;
}
