/* AI-authored alternate shell translation unit. Stage 1 stays independent.
 * Keep all command parsing, event loop and teardown in the normal shell. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE
#endif
#include <bender.h>
#include "stage2-host.h"

static BenderTable *stage2_core(BenderTable *replacements) {
    BenderTable *env = bender_core_env(replacements);
    bender_gcroot(bender_wrap_table(env));
    bender_stage2_start(env);
    bender_gcunroot(bender_wrap_table(env));
    return env;
}

static void stage2_exit(void) {
    bender_stage2_stop();
    bender_deinit_for_exit();
}

#define bender_core_env stage2_core
#define bender_deinit_for_exit stage2_exit
#include "../../src/mainclient/shell.c"
