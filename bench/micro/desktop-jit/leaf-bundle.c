/* AI-authored bridge for exactly one generated translation unit. */
#include "leaf-bundle.h"

const BenderNativeCode *bender_jit_executor_unit_v1(void);

__attribute__((visibility("default")))
DesktopLeafUnit desktop_leaf_bundle_v1(void) {
    return (DesktopLeafUnit){DESKTOP_LEAF_UNIT_VERSION, sizeof(DesktopLeafUnit),
                            sizeof(BenderNativeCode), DESKTOP_LEAF_FIXTURE,
                            bender_jit_executor_unit_v1()};
}
