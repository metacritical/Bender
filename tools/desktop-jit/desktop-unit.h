/* AI-authored private envelope; shared by this desktop host and its generated unit. */
#ifndef DESKTOP_JIT_UNIT_H
#define DESKTOP_JIT_UNIT_H
#include <bender.h>
#include <stddef.h>
#define DESKTOP_LAYOUT { BENDER_CURRENT_CONFIG_BITS, sizeof(Bender), sizeof(BenderNativeCode), \
    sizeof(BenderFuncDef), offsetof(BenderFuncDef,bytecode), offsetof(BenderFuncDef,constants), \
    sizeof(BenderStackFrame), offsetof(BenderStackFrame,pc), BENDER_FRAME_SIZE, \
    sizeof(BenderFiber), offsetof(BenderFiber,data), offsetof(BenderFiber,frame), \
    BENDER_VERSION_MAJOR, BENDER_VERSION_MINOR, BENDER_VERSION_PATCH }
typedef struct {
    uint32_t version, bytes, layout[15];
    const BenderNativeCode *code;
    int (*matches)(BenderFuncDef *,const BenderNativeCode *);
    uint64_t (*entries)(void);
    uint64_t (*ops)(void);
} Unit;
#define DESKTOP_EXPORT_LEAF(id) \
    static uint64_t desktop_entries(void) { return nx_##id##_entries; } \
    static uint64_t desktop_ops(void) { return nx_##id##_ops; } \
    __attribute__((visibility("default"))) const Unit *desktop_jit_unit(void) { \
        static const Unit u={1,sizeof(Unit),DESKTOP_LAYOUT,&nx_##id##_code,bender_native_matches, \
                             desktop_entries,desktop_ops}; \
        return bender_jit_executor_unit_v1()==u.code ? &u : NULL; \
    }
#endif
