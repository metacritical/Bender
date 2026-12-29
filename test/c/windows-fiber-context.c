/* AI-authored compile-only check. From a 64-bit Visual Studio Developer
 * Command Prompt at the repository root:
 * cl /nologo /Zs /Isrc\include /Isrc\conf test\c\windows-fiber-context.c
 */
#include "bender.h"
/* Exercise the public native ABI's layout checks in cl's default C mode. */
#include "bender-native-v2.h"

#if !defined(BENDER_WINDOWS) || !defined(BENDER_64)
#error "This check requires a 64-bit Windows target"
#endif

/* The public C client and assembly switcher must agree on the saved SP. */
typedef char WindowsFiberContextLayout[
    sizeof(BenderFiberCtx) == sizeof(void *) &&
    offsetof(BenderFiberCtx, sp) == 0 &&
    sizeof(((BenderFiberCtx *)0)->sp) == sizeof(void *) ? 1 : -1];
