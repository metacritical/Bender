/* AI-authored private, fixture-only bridge. Not a Bender ABI. */
#ifndef DESKTOP_LEAF_BUNDLE_H
#define DESKTOP_LEAF_BUNDLE_H
#include <bender.h>

typedef struct {
    uint32_t version, size, code_size, fixture;
    const BenderNativeCode *code;
} DesktopLeafUnit;

#define DESKTOP_LEAF_UNIT_VERSION 1u
#define DESKTOP_LEAF_FIXTURE UINT32_C(0x4c454146)
typedef DesktopLeafUnit (*DesktopLeafGetter)(void);
DesktopLeafUnit desktop_leaf_bundle_v1(void);
#endif
