/* Textual implementation include: compiler visibility is preserved. */
#ifndef BENDER_AMALG
#include <bender-native-gc-gate.h>
#endif

#define BENDER_GC_VM_READ(vm, field) ((vm)->field)

/* Pure predicate for a materialized native gate. The VM dispatch below uses
 * the same threshold helpers in the same order. */
#if defined(BENDER_NATIVE_FIB_FRAME_SUPPORTED)
__attribute__((always_inline))
#endif
static inline int vm_gc_due_at(BenderVM *v, BenderFiber *f) {
    return BENDER_GC_GATE_DUE(BENDER_GC_VM_READ, v, f);
}
#undef BENDER_GC_VM_READ

#define maybe_collect() do { \
    BenderFiber *mcf_ = bender_vm.fiber; BENDER_PRESSURE_SAFE("vm"); \
    if (BENDER_UNLIKELY(bender_gc_gate_major(bender_vm.next_collection, \
            bender_vm.gc_interval, bender_vm.gc_major_live_blocks))) bender_collect(); \
    else if (BENDER_UNLIKELY(bender_gc_gate_scoped(mcf_, bender_vm.gc_minor_threshold))) { \
        if (mcf_->heap_strict && mcf_->proc) bender_collect_process_probed(mcf_->proc); \
        else bender_collect_fiber_minor_probed(mcf_); \
    } else if (BENDER_UNLIKELY(bender_gc_gate_global(bender_vm.gc_young_bytes, \
            bender_vm.gc_minor_threshold, bender_vm.block_count))) bender_collect_minor(); \
} while (0)
