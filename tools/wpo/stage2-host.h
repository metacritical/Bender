/* AI-authored shell hooks for the linked Stage 2 optimizer. */
#ifndef BENDER_WPO_STAGE2_HOST_H
#define BENDER_WPO_STAGE2_HOST_H

#include <bender.h>

/* Call in the shell's VM after bender_core_env and before running cli-main.
 * Publishes wpo/stage2-attach and, if restoration succeeds, wpo/stage2-kernel.
 * The attach hook returns whether its function has the validated descriptor. */
void bender_stage2_start(BenderTable *env);

/* Call in the same VM before teardown. Reports opt-in statistics once. */
void bender_stage2_stop(void);

#endif
