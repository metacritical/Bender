/* AI-authored private test launcher for verified ARM64 region words.
 * Include after generated glue so raw_regions contains only verified output.
 */
#ifndef BENDER_TEST_NATIVE_BACKEND_MAP_H
#define BENDER_TEST_NATIVE_BACKEND_MAP_H
#if !defined(__APPLE__) || !defined(__aarch64__) || defined(__arm64e__)
#error raw-region tests require arm64 macOS with unsigned code pointers
#endif
#include <sys/mman.h>
#include <unistd.h>

extern int bender_execmem_seal(void *, size_t);
typedef void (*NBRawRegion)(BenderNativeBackendState *, int (*)(int));
static NBRawRegion nb_raw_functions[sizeof raw_regions / sizeof raw_regions[0]];
static void *nb_mapping;
static size_t nb_mapping_size;

static void nb_map_regions(void) {
    size_t total = 0;
    _Static_assert(sizeof(void *) == sizeof nb_raw_functions[0], "raw code pointer size");
    for (size_t k = 0; k < sizeof nb_raw_functions / sizeof nb_raw_functions[0]; k++) {
        assert(raw_regions[k].size > 0 && raw_regions[k].size <= 4096 * sizeof(uint32_t));
        total += raw_regions[k].size;
    }
    long page = sysconf(_SC_PAGESIZE);
    assert(page > 0);
    nb_mapping_size = (total + (size_t)page - 1) / (size_t)page * (size_t)page;
    nb_mapping = mmap(NULL, nb_mapping_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    assert(nb_mapping != MAP_FAILED);
    size_t offset = 0;
    for (size_t k = 0; k < sizeof nb_raw_functions / sizeof nb_raw_functions[0]; k++) {
        void *entry = (char *)nb_mapping + offset;
        memcpy(entry, raw_regions[k].words, raw_regions[k].size);
        memcpy(nb_raw_functions + k, &entry, sizeof entry);
        offset += raw_regions[k].size;
    }
    assert(bender_execmem_seal(nb_mapping, nb_mapping_size));
}

static void nb_unmap_regions(void) {
    assert(!munmap(nb_mapping, nb_mapping_size));
}
#endif
