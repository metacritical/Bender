/* AI-authored. The image supplies a compiler callback, not a VM or GC
 * pointer. A standalone image's policy applies to all its interpreter VMs. */
#ifndef BENDER_AMALG
#include "features.h"
#include <bender.h>
#include "state.h"
#include "util.h"
#include "execmem.h"
#endif
#if defined(BENDER_FFI_JIT) && defined(BENDER_WINDOWS)
#include <windows.h>
#elif defined(BENDER_FFI_JIT)
#include <sys/mman.h>
#endif

static volatile BenderAtomicInt execmem_forbidden;
#if defined(__APPLE__) && defined(__aarch64__) && defined(BENDER_FFI_JIT)
typedef int (*BJEntry)(BenderFuncDef *, Bender *);
static BJEntry execmem_compiler;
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
#if defined(__APPLE__) && defined(__aarch64__) && defined(BENDER_FFI_JIT)
    bender_vm.auto_jit_entry = bender_atomic_load(&execmem_forbidden) ? NULL :
                               __atomic_load_n(&execmem_compiler, __ATOMIC_ACQUIRE);
#else
    bender_vm.auto_jit_entry = NULL;
#endif
}

BENDER_API void bender_auto_jit_bind(BenderBuildConfig c, size_t def_size, size_t pc_offset,
                                     int (*entry)(BenderFuncDef *, Bender *)) {
#if defined(__APPLE__) && defined(__aarch64__) && defined(BENDER_FFI_JIT)
    if (entry && bender_execmem_permitted() && c.major == BENDER_VERSION_MAJOR &&
        c.minor == BENDER_VERSION_MINOR && c.patch == BENDER_VERSION_PATCH &&
        c.bits == BENDER_CURRENT_CONFIG_BITS && def_size == sizeof(BenderFuncDef) &&
        pc_offset == offsetof(BenderFuncDef, bytecode)) {
        BJEntry empty = NULL;
        __atomic_compare_exchange_n(&execmem_compiler, &empty, entry, 0, __ATOMIC_RELEASE, __ATOMIC_RELAXED);
        bender_execmem_init_vm();
    }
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
