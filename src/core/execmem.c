/* AI-authored. The image supplies a compiler callback, not a VM or GC
 * pointer. A standalone image's policy applies to all its interpreter VMs. */
#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#include "state.h"
#include "util.h"
#include "execmem.h"
#if defined(BENDER_JIT_LOOP_PROBE) && defined(__APPLE__) && defined(BENDER_DIRECT_ARM64) && defined(__clang__)
#include "fiber.h"
#include "gc.h"
#endif
#include "native_registry_internal.h"
#endif
#include <bender-native-helper.h>
#if defined(BENDER_FFI_JIT) && defined(BENDER_WINDOWS)
#include <windows.h>
#elif defined(BENDER_FFI_JIT)
#include <sys/mman.h>
#endif

static volatile BenderAtomicInt execmem_forbidden;
#ifdef BENDER_DIRECT_JIT
typedef int (*BJEntry)(BenderFuncDef *, Bender *);
static BJEntry execmem_compiler;
#ifdef BENDER_JIT_LOOP_PROBE
typedef int (*BJLoop)(const uint32_t *, unsigned, unsigned, Bender *);
static BJLoop execmem_loop;
#endif
#endif

/* Called before bender_init by hard-off launchers. No runtime enable API. */
BENDER_API void bender_execmem_forbid(void) {
    bender_atomic_store_release(&execmem_forbidden, 1);
}

int bender_execmem_permitted(void) {
#ifdef BENDER_FFI_JIT
    return !(bender_vm.sandbox_flags & BENDER_SANDBOX_FFI_JIT) &&
           !bender_atomic_load(&execmem_forbidden);
#else
    return 0;
#endif
}

void bender_execmem_init_vm(void) {
#ifdef BENDER_JIT_LOOP_PROBE
    bender_vm.auto_jit_loop = NULL;
#endif
#ifdef BENDER_DIRECT_JIT
    bender_vm.auto_jit_entry = bender_atomic_load(&execmem_forbidden) ? NULL :
                               __atomic_load_n(&execmem_compiler, __ATOMIC_ACQUIRE);
#ifdef BENDER_JIT_LOOP_PROBE
    if (bender_vm.auto_jit_entry)
        bender_vm.auto_jit_loop = __atomic_load_n(&execmem_loop, __ATOMIC_ACQUIRE);
#endif
#else
    bender_vm.auto_jit_entry = NULL;
#endif
}

#if defined(BENDER_JIT_LOOP_PROBE) && defined(BENDER_DIRECT_JIT)
/* AI-authored opt-in diagnostic. The leaf compiler has already checked
 * its runtime ABI. A different launcher may not replace its loop hook. */
BENDER_API void bender_auto_jit_bind_loop(BJEntry owner, BJLoop loop) {
    if (!owner || !loop || bender_vm.auto_jit_entry != owner || !bender_execmem_permitted()) return;
    BJLoop empty = NULL;
    __atomic_compare_exchange_n(&execmem_loop, &empty, loop, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
    bender_execmem_init_vm();
}

#if defined(__APPLE__) && defined(BENDER_DIRECT_ARM64) && defined(__clang__)
volatile BenderAtomicInt bender_jit_indexed_enabled;
volatile BenderAtomicInt bender_jit_capture_bound_enabled;

BENDER_API void bender_auto_jit_enable_indexed(BJEntry owner) {
    if (owner && bender_vm.auto_jit_entry == owner && bender_vm.auto_jit_loop &&
        bender_execmem_permitted())
        bender_atomic_store_release(&bender_jit_indexed_enabled, 1);
}

BENDER_API void bender_auto_jit_enable_capture_bound(BJEntry owner) {
    if (owner && bender_vm.auto_jit_entry == owner && bender_vm.auto_jit_loop &&
        bender_execmem_permitted())
        bender_atomic_store_release(&bender_jit_capture_bound_enabled, 1);
}

/* Walk real ancestor links rather than trusting the environment's offset as
 * a frame pointer. Each step must step back over at least a frame header. */
static const Bender *execmem_ancestor_slots(BenderFiber *fiber, const BenderStackFrame *frame,
                                          const BenderFuncEnv *env) {
    int32_t offset = env->offset;
    if (offset < BENDER_FRAME_SIZE || env->as.fiber != fiber) return NULL;
    for (int32_t child = fiber->frame;;) {
        int32_t parent = frame->prevframe;
        if (parent < offset || parent > child - BENDER_FRAME_SIZE) return NULL;
        Bender *slots = fiber->data + parent;
        frame = bender_stack_frame(slots);
        if (parent == offset) {
            /* The full defining frame must fit before the younger frame's
             * header. Subtract only after checking the ordered offsets. */
            if (env->length > child - BENDER_FRAME_SIZE - parent || frame->env != env ||
                !frame->func || !frame->func->def || frame->func->def->slotcount != env->length)
                return NULL;
            return slots;
        }
        child = parent;
    }
}

/* Resolve LDU against this invocation's actual closure. A detached cell or
 * a same-fiber ancestor slot is stable during the call-free numeric batch.
 * The launcher receives a boxed copy, and a VM poll can run only after the
 * batch returns. Negative offsets still belong to the interpreter validator. */
BENDER_API int bender_auto_jit_capture_bound(Bender *frame, uint32_t word, Bender *bound) {
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_work_counting) return 0;
#endif
    BenderFiber *fiber = bender_vm.fiber;
    if (!fiber || !fiber->data || fiber->frame < BENDER_FRAME_SIZE || fiber->frame >= fiber->capacity ||
        frame != fiber->data + fiber->frame ||
        (word & 255u) != JOP_LOAD_UPVALUE) return 0;
    const BenderStackFrame *current = bender_stack_frame(frame);
    BenderFunction *func = current->func;
    int32_t eindex = (word >> 16) & 255u, vindex = word >> 24;
    if (!func || !func->def || eindex >= func->def->environments_length) return 0;
    BenderFuncEnv *env = func->envs[eindex];
    if (!env || bender_gc_type(&env->gc) != BENDER_MEMORY_FUNCENV || vindex >= env->length) return 0;
    const Bender *values = env->offset == 0 ? env->as.values : execmem_ancestor_slots(fiber, current, env);
    if (!values) return 0;
    *bound = values[vindex];
    return 1;
}

/* Only skip a closed helper when PUSH2, call-frame installation and
 * return cannot grow the frame or trigger the GC gates. Respect the same
 * inline eligibility and verified AOT priority as the native strip. */
BENDER_API int bender_auto_jit_callee_ok(BenderFiber *fiber, BenderFunction *callee) {
#if BENDER_NATIVE_DIVIDE_AVAILABLE
    /* The separately built launcher may not share the VM's divide mode.
     * Refuse in the runtime's own compilation context before entering
     * a helper whose arithmetic would bypass that mode. */
    (void)fiber;
    (void)callee;
    return 0;
#else
    const BenderFuncDef *d = callee->def;
    const int32_t headroom = d->slotcount + BENDER_FRAME_SIZE;
    if (callee->gc.flags & BENDER_FUNCFLAG_TRACE) return 0;
#ifdef BENDER_NATIVE_EXECUTORS
    if (bender_native_work_counting || d->native_code ||
        (bender_vm.native_gate && d->native_attach_gen != bender_native_registry_generation_hint()))
        return 0;
#endif
    return fiber->capacity - fiber->stackstart >= headroom &&
           bender_native_strip_call_ok(fiber, headroom, 1) && !bender_native_gc_due();
#endif
}
#endif
#endif

#ifdef BENDER_DIRECT_JIT
/* This symbol exists only in a direct-capable runtime. Explicit launchers
 * require it, even when runtime options skip JIT startup for a particular run. */
BENDER_API int bender_auto_jit_bind_direct(BenderBuildConfig c, size_t def_size, size_t pc_offset,
                                          int (*entry)(BenderFuncDef *, Bender *)) {
    if (entry && bender_execmem_permitted() && c.major == BENDER_VERSION_MAJOR &&
        c.minor == BENDER_VERSION_MINOR && c.patch == BENDER_VERSION_PATCH &&
        c.bits == BENDER_CURRENT_CONFIG_BITS && def_size == sizeof(BenderFuncDef) &&
        pc_offset == offsetof(BenderFuncDef, bytecode)) {
        BJEntry empty = NULL;
        __atomic_compare_exchange_n(&execmem_compiler, &empty, entry, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
        bender_execmem_init_vm();
        return bender_vm.auto_jit_entry == entry;
    }
    return 0;
}
#endif

BENDER_API void bender_auto_jit_bind(BenderBuildConfig c, size_t def_size, size_t pc_offset,
                                     int (*entry)(BenderFuncDef *, Bender *)) {
#ifdef BENDER_DIRECT_JIT
    (void)bender_auto_jit_bind_direct(c, def_size, pc_offset, entry);
#else
    (void)c; (void)def_size; (void)pc_offset; (void)entry;
#endif
}

/* Both front ends use the same final permission check, W→X transition and
 * instruction-cache synchronization. Caller owns the mapping on failure. */
BENDER_API int bender_execmem_seal(void *p, size_t bytes) {
#ifdef BENDER_FFI_JIT
    if (!bender_execmem_permitted()) return 0;
#ifdef BENDER_WINDOWS
    DWORD old;
    if (!VirtualProtect(p, bytes, PAGE_EXECUTE_READ, &old)) return 0;
    return FlushInstructionCache(GetCurrentProcess(), p, bytes) != 0;
#else
    if (mprotect(p, bytes, PROT_READ | PROT_EXEC)) return 0;
#if defined(__clang__) || defined(__GNUC__)
    __builtin___clear_cache((char *)p, (char *)p + bytes);
#endif
    return 1;
#endif
#else
    (void)p; (void)bytes;
    return 0;
#endif
}
