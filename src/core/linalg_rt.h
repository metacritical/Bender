/* AI-authored: linalg's C bridge (linalg_rt.c) and worker pool (linalg_pool.c). */
#ifndef BENDER_LINALG_RT_H
#define BENDER_LINALG_RT_H
int bender_linalg_perf_cores(void);
void bender_lib_linalg_metal(BenderTable *env);
void bender_lib_linalg_ane(BenderTable *env);
void bender_lib_linalg_pool(BenderTable *env);
#endif
