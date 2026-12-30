/* AI-authored internal prospective snapshot. Not an execution lease. */
#ifndef BENDER_NATIVE_REGISTRY_INTERNAL_H
#define BENDER_NATIVE_REGISTRY_INTERNAL_H
#ifndef BENDER_AMALG
#include <bender.h>
#endif
/* AI-authored: real programs emit hundreds of descriptors once private module
 * functions are registered (ttfx: 902). The old cap of 256 silently dropped
 * every descriptor past it, so those definitions could never attach. The
 * tables are static and small (~20 bytes per slot). */
#define BENDER_NATIVE_REGISTRY_MAX 4096
typedef struct {
    uint32_t generation;
    const BenderNativeCode *unique;
    int poisoned;
    int ambiguous;
} BenderNativeRegistrySnapshot;
uint32_t bender_native_registry_generation_hint(void);
/* AI-authored (P3h): see bender_native_work_counters (native_registry.c). */
extern int bender_native_work_counting;
enum BenderSiteEvent {
    BENDER_WORK_DISPATCH = BENDER_WORK_EVENT_COUNT, BENDER_WORK_ENTER,
    BENDER_WORK_EXIT, BENDER_WORK_INTERRUPT, BENDER_WORK_SITE_COUNT
};
void bender_work_site_tick(BenderFuncDef *def, const uint32_t *pc, int event);
void bender_work_site_finish(void);
/* AI-authored (native-regression fix): inline twin of bender_native_region_allowed for the VM's
 * attach points, where `n` is known non-NULL. */
static inline int bender_native_region_bit(const BenderNativeCode *n, uint32_t pc) {
    return n->region_mask && pc < (uint32_t)n->length &&
           ((n->region_mask[pc >> 6] >> (pc & 63)) & 1u);
}
/* AI-authored (native-regression fix): 1 when `n` admits entry at some PC
 * after `pc` (cold: run once per attach point that missed). */
static inline int bender_native_region_after(const BenderNativeCode *n, uint32_t pc) {
    if (!n->region_mask) return 0;
    uint32_t next = pc + 1u;
    int32_t words = n->region_mask_words;
    if (next >= (uint32_t)n->length) return 0;
    uint32_t w = next >> 6;
    if (n->region_mask[w] >> (next & 63)) return 1;
    for (w = w + 1; (int32_t)w < words; w++)
        if (n->region_mask[w]) return 1;
    return 0;
}
#ifdef BENDER_NATIVE_EXECUTORS
/* AI-authored: look up the current frame again after a call, pop or
 * collection. The executor at entry may belong to another definition. */
static inline int bender_native_defers_pc(BenderFiber *f) {
    BenderStackFrame *frame = (BenderStackFrame *)(f->data + f->frame - BENDER_FRAME_SIZE);
    const BenderNativeCode *code = frame->func->def->native_code;
    return code && (code->frame_contract & BENDER_NATIVE_DEFER_PC);
}

/* AI-authored (C1): locked half of the VM lazy-attach probe (vm_native_attach.h). */
void bender_native_attach_recheck(BenderFuncDef *d);
int bender_native_child_unclaimed(const BenderFuncDef *child, uint32_t *generation);
#endif
BenderNativeRegistrySnapshot bender_native_registry_snapshot(BenderFuncDef *d);
int bender_native_forward_matches(BenderFuncDef *, const BenderNativeCode *);
const BenderNativeForwardCode *bender_native_forward_descriptor(
    const BenderFuncDef *, const BenderNativeCode *);
#if defined(BENDER_NATIVE_REGISTRY_TESTING) && defined(BENDER_NATIVE_EXECUTORS)
void bender_native_registry_test_near_wrap(void);
#endif
#endif
