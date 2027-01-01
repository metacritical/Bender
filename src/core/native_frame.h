/* AI-authored (general native tier, Step 1): internal interface of the
 * light-frame runtime (native_frame.c). The generated-code side is
 * src/include/bender-native-frame.h. */
#ifndef BENDER_NATIVE_FRAME_INTERNAL_H_defined
#define BENDER_NATIVE_FRAME_INTERNAL_H_defined

#ifndef BENDER_AMALG
#include "bender-features.h"
#include <bender.h>
#endif

/* Recompute bender_vm.native_calls_ok from its inputs (see state.h). Call
 * after every write of: profile_table, the traced-function count, the
 * code-mutated bit, the native gate or continuation switch. Cheap: a few
 * loads. */
void bender_native_calls_refresh(void);

/* Owned by vm.c: a separately compiled executor cannot detect VM-only hooks. */
extern const int bender_native_vm_gate_hook;
int bender_native_leaf_frame_room(BenderFiber *f, int32_t slots);
int bender_native_call_frame_room(BenderFiber *f, int32_t slots, int32_t argc);

/* A function gained (+1) or lost (-1) its TRACE flag. */
void bender_native_calls_traced(int delta);

/* A breakpoint bit was written into a definition: light calls stay off for
 * the rest of the process, because a light call skips the descriptor
 * re-validation that notices modified bytecode. */
void bender_native_calls_code_mutated(void);

/* AI-authored (P10 Phase C): boundary recorders (vm.c), also declared in
 * the public bender-native-frame.h for generated code. */
BENDER_API void bender_profile_record_call(BenderFunction *func, const Bender *argv, int32_t argc);
BENDER_API void bender_profile_record_return(BenderFunction *func, Bender retval);

/* AI-authored (nursery Step 2): NfCtx.ytop for a native entry on fiber f
 * (gc_young_pages.c): f->young_top when an inline young birth in generated
 * code is exactly the runtime's, else NULL. */
char **bender_young_native_cursor(BenderFiber *f);

#endif
