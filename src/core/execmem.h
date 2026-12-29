/* AI-authored shared runtime policy for the automatic tier and executable
 * FFI memory. Startup denial is monotone; sandbox restrictions are VM-local. */
#ifndef BENDER_EXECMEM_H
#define BENDER_EXECMEM_H
void bender_execmem_init_vm(void);
int bender_execmem_permitted(void);
BENDER_API void bender_execmem_forbid(void);
BENDER_API int bender_execmem_seal(void *, size_t);
BENDER_API void bender_auto_jit_bind(BenderBuildConfig, size_t, size_t,
                                     int (*entry)(BenderFuncDef *, Bender *));
#ifdef BENDER_DIRECT_JIT
BENDER_API int bender_auto_jit_bind_direct(BenderBuildConfig, size_t, size_t,
                                          int (*entry)(BenderFuncDef *, Bender *));
#if defined(BENDER_JIT_LOOP_PROBE) && defined(__APPLE__) && defined(BENDER_DIRECT_ARM64) && defined(__clang__)
extern volatile BenderAtomicInt bender_jit_indexed_enabled;
extern volatile BenderAtomicInt bender_jit_vector_update_enabled;
#endif
#endif
#endif
