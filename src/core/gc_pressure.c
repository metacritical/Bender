/* AI-authored C1a observational pressure oracle. No trigger changes. */
#ifndef BENDER_AMALG
#include "gc_internal.h"
#endif
#if BENDER_GC_PRESSURE_ORACLE
static int pressure_on(void) {
    const char *v = getenv("BENDER_GC_PRESSURE_ORACLE");
    return v && !strcmp(v, "1");
}
void bender_pressure_reset(void) {
    bender_vm.pressure_bytes = 0;
    bender_vm.pressure_modulo = 0;
    bender_vm.pressure_saturated = 0;
    memset(bender_vm.pressure_category, 0, sizeof(bender_vm.pressure_category));
    memset(bender_vm.pressure_category_modulo, 0, sizeof(bender_vm.pressure_category_modulo));
    bender_vm.pressure_category_saturated = 0;
    bender_vm.pressure_epoch_seen = 0;
}
void bender_pressure_charge(size_t bytes, unsigned category) {
    bender_assert(category < 7, "pressure category");
    bender_vm.pressure_modulo += bytes;
    bender_vm.pressure_category_modulo[category] += bytes;
    if (UINT64_MAX - bender_vm.pressure_bytes < bytes) {
        bender_vm.pressure_bytes = UINT64_MAX;
        bender_vm.pressure_saturated = 1;
    } else bender_vm.pressure_bytes += bytes;
    uint64_t *v = bender_vm.pressure_category + category;
    if (UINT64_MAX - *v < bytes) {
        *v = UINT64_MAX;
        bender_vm.pressure_category_saturated |= 1u << category;
    } else *v += bytes;
}
/* Per-legacy-epoch diagnostic: -1 means indeterminate (overflow). */
static int pressure_due(uint64_t object, uint64_t promoted, uint64_t interval,
                        uint64_t live, uint64_t *threshold) {
    if (live > (UINT64_MAX - interval) / 1024) {
        *threshold = UINT64_MAX;
        return -1;
    }
    *threshold = interval + live * 1024;
    if (UINT64_MAX - object < promoted) return -1;
    return object + promoted >= *threshold;
}
void bender_pressure_check(const char *kind) {
    if (!pressure_on()) return;
    size_t sum = 0;
    for (unsigned i = 0; i < 7; i++) sum += bender_vm.pressure_category_modulo[i];
    bender_assert(sum == bender_vm.pressure_modulo, "pressure category sum");
    bender_assert(sum == bender_vm.next_collection, "pressure oracle modulo mismatch");
    if (!bender_vm.pressure_saturated)
        bender_assert((size_t)bender_vm.pressure_bytes == sum, "pressure oracle total mismatch");
    uint64_t threshold;
    int due = pressure_due(bender_vm.pressure_category[0], bender_vm.pressure_category[6],
                           bender_vm.gc_interval, bender_vm.gc_major_live_blocks, &threshold);
    if (bender_vm.pressure_category_saturated & ((1u << 0) | (1u << 6))) due = -1;
    fprintf(stderr, "[pressure-oracle] kind=%s legacy_sum=%llu modulo=%zu legacy=%zu saturated=%u object=%llu array=%llu fiber=%llu wrap=%llu explicit=%llu external=%llu promoted=%llu threshold=%llu epoch_due=%s\n",
            kind, (unsigned long long)bender_vm.pressure_bytes, sum, bender_vm.next_collection,
            bender_vm.pressure_saturated,
            (unsigned long long)bender_vm.pressure_category[0],
            (unsigned long long)bender_vm.pressure_category[1],
            (unsigned long long)bender_vm.pressure_category[2],
            (unsigned long long)bender_vm.pressure_category[3],
            (unsigned long long)bender_vm.pressure_category[4],
            (unsigned long long)bender_vm.pressure_category[5],
            (unsigned long long)bender_vm.pressure_category[6],
            (unsigned long long)threshold, due < 0 ? "indeterminate" : due ? "due" : "not-due");
}
void bender_pressure_safe(const char *site) {
    if (!pressure_on()) return;
    uint64_t threshold;
    int due = pressure_due(bender_vm.pressure_category[0], bender_vm.pressure_category[6],
                           bender_vm.gc_interval, bender_vm.gc_major_live_blocks, &threshold);
    if (bender_vm.pressure_category_saturated & ((1u << 0) | (1u << 6))) due = -1;
    if (due != 0 && !bender_vm.pressure_epoch_seen) {
        bender_vm.pressure_epoch_seen = 1;
        fprintf(stderr, "[pressure-epoch] site=%s spawned=%.0f object=%llu promoted=%llu threshold=%llu state=%s\n",
                site, bender_lane_probe_self()->procs_spawned,
                (unsigned long long)bender_vm.pressure_category[0],
                (unsigned long long)bender_vm.pressure_category[6], (unsigned long long)threshold,
                due < 0 ? "indeterminate" : "due");
    }
}
#endif
