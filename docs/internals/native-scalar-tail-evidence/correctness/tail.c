#include <float.h>
#include <math.h>
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_800_entries, nx_800_edges, nx_800_fallbacks, nx_800_ops, nx_800_vmexits, nx_800_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_800_retired[15];
static BENDER_THREAD_LOCAL uint8_t nx_800_retired_overflow[15];
#endif
static const uint32_t nx_800_words[] = {66331,1067,263459,394526,17040901,33949450,117637894,394267,4294965788,16975137,197918,33752582,1539,33752584,1539};
static const BenderNativeConstant nx_800_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_800_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_800(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_800_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_800_retired[K] == UINT64_MAX) nx_800_retired_overflow[K] = 1; else nx_800_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
case 2: goto L2;
case 3: goto L3;
case 4: goto L4;
case 5: goto L5;
case 6: goto L6;
case 7: goto L7;
case 8: goto L8;
case 9: goto L9;
case 10: goto L10;
case 11: goto L11;
case 12: goto L12;
case 13: goto L13;
case 14: goto L14;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[3] = s[1]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
#if !defined(BENDER_NATIVE_SCALAR_LOOP_TAIL) || BENDER_NATIVE_SCALAR_LOOP_TAIL
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h2_generic_;
#endif
double nxsl_n_[8] = {0};
int nxsl_b_[8] = {0};
int nxsl_tag_[8] = {0};
int nxsl_dirty_[8] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[4] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(2);
#endif
goto nxsl_h2_p2_;
nxsl_h2_p2_: { /* original PC 2 */
nxsl_b_[5] = nxsl_n_[4] < nxsl_n_[0];
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h2_p3_;
}
nxsl_h2_p3_: { /* original PC 3 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h2_p9_;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h2_p4_;
}
nxsl_h2_p4_: { /* original PC 4 */
double nxsl_result_ = nxsl_n_[4] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L4;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h2_p5_;
}
nxsl_h2_p5_: { /* original PC 5 */
double nxsl_result_ = nxsl_n_[6] * nxsl_n_[2];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L5;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_p6_;
}
nxsl_h2_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L6;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h2_p7_;
}
nxsl_h2_p7_: { /* original PC 7 */
nxsl_n_[4] = nxsl_n_[6];
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h2_p8_;
}
nxsl_h2_p8_: { /* original PC 8 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
NX_EXIT(8, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h2_p2_;
}
nxsl_h2_p9_: { /* original PC 9 */
#ifdef BENDER_NATIVE_SCALAR_TAIL_HOOK
BENDER_NATIVE_SCALAR_TAIL_HOOK(9);
#endif
nxsl_b_[5] = nxsl_n_[3] > nxsl_n_[1];
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h2_p10_;
}
nxsl_h2_p10_: { /* original PC 10 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h2_p13_;
}
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h2_p11_;
}
nxsl_h2_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[2];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h2_p12_;
}
nxsl_h2_p12_: { /* original PC 12 */
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L12;
}
nxsl_h2_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[3] - nxsl_n_[2];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L13;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h2_p14_;
}
nxsl_h2_p14_: { /* original PC 14 */
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L14;
}
}
nxsl_h2_generic_:;
#endif
#else
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h2_generic_;
#endif
double nxsl_n_[8] = {0};
int nxsl_b_[8] = {0};
int nxsl_tag_[8] = {0};
int nxsl_dirty_[8] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h2_generic_; }
nxsl_tag_[4] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(2);
#endif
goto nxsl_h2_p2_;
nxsl_h2_p2_: { /* original PC 2 */
nxsl_b_[5] = nxsl_n_[4] < nxsl_n_[0];
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h2_p3_;
}
nxsl_h2_p3_: { /* original PC 3 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L9;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h2_p4_;
}
nxsl_h2_p4_: { /* original PC 4 */
double nxsl_result_ = nxsl_n_[4] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L4;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h2_p5_;
}
nxsl_h2_p5_: { /* original PC 5 */
double nxsl_result_ = nxsl_n_[6] * nxsl_n_[2];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L5;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_p6_;
}
nxsl_h2_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L6;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h2_p7_;
}
nxsl_h2_p7_: { /* original PC 7 */
nxsl_n_[4] = nxsl_n_[6];
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h2_p8_;
}
nxsl_h2_p8_: { /* original PC 8 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
NX_EXIT(8, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h2_p2_;
}
}
nxsl_h2_generic_:;
#endif
#endif

NX_TICK();
NX_NUM(4,2);
NX_NUM(0,2);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L9;
}
L4:;
NX_TICK();
NX_NUM(4,4);
s[6] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L5:;
NX_TICK();
NX_NUM(6,5);
NX_NUM(2,5);
s[7] = bender_wrap_number(bender_unwrap_number(s[6]) * bender_unwrap_number(s[2]));
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(7,6);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[7]));
L7:;
NX_TICK();
s[4] = s[6]; NX_RETIRE(7);
L8:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(8,BENDER_NATIVE_INTERRUPT);
goto L2;
L9:;
NX_TICK();
NX_NUM(3,9);
NX_NUM(1,9);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) > bender_unwrap_number(s[1]));
L10:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L13;
}
L11:;
NX_TICK();
NX_NUM(3,11);
NX_NUM(2,11);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[2]));
L12:;
NX_BOUNDARY(12);
L13:;
NX_TICK();
NX_NUM(3,13);
NX_NUM(2,13);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) - bender_unwrap_number(s[2]));
L14:;
NX_BOUNDARY(14);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_800_code = {nx_800,nx_800_words,nx_800_constants,nx_800_mask,15,8,3,3,3,1625030656,0,1};

#include <float.h>
#include <math.h>
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_801_entries, nx_801_edges, nx_801_fallbacks, nx_801_ops, nx_801_vmexits, nx_801_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_801_retired[23];
static BENDER_THREAD_LOCAL uint8_t nx_801_retired_overflow[23];
#endif
static const uint32_t nx_801_words[] = {66331,132123,1323,329251,853534,33883940,329502,17106949,134482186,151192326,1052,17106949,134482186,151192328,33817606,17106181,4294963996,16975393,198174,67307270,1795,67307272,1795};
static const BenderNativeConstant nx_801_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_801_mask[] = {0x000000000003ffff};
static BenderNativeStep nx_801(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_801_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_EDGE() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_801_retired[K] == UINT64_MAX) nx_801_retired_overflow[K] = 1; else nx_801_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_fast
#define NX_BUFFER_PUT bender_native_buffer_put_fast
#define NX_TABLE_PUT bender_native_table_put_fast
#define NX_COMMIT_NONE
#endif
NX_ENTRY();
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_INT32(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } { double nxd_ = bender_unwrap_number(s[S]); if (!(nxd_ >= -2147483648.0 && nxd_ <= 2147483647.0 && nxd_ == (double)(int32_t)nxd_)) { NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } } while (0)
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
case 2: goto L2;
case 3: goto L3;
case 4: goto L4;
case 5: goto L5;
case 6: goto L6;
case 7: goto L7;
case 8: goto L8;
case 9: goto L9;
case 10: goto L10;
case 11: goto L11;
case 12: goto L12;
case 13: goto L13;
case 14: goto L14;
case 15: goto L15;
case 16: goto L16;
case 17: goto L17;
case 18: goto L18;
case 19: goto L19;
case 20: goto L20;
case 21: goto L21;
case 22: goto L22;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[3] = s[1]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = s[2]; NX_RETIRE(1);
L2:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
#if !defined(BENDER_NATIVE_SCALAR_LOOP_TAIL) || BENDER_NATIVE_SCALAR_LOOP_TAIL
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h3_generic_;
#endif
double nxsl_n_[10] = {0};
int nxsl_b_[10] = {0};
int nxsl_tag_[10] = {0};
int nxsl_dirty_[10] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[5], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[4] = 1;
nxsl_n_[5] = bender_unwrap_number(s[5]);
if (!isfinite(nxsl_n_[5])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[5] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(3);
#endif
goto nxsl_h3_p3_;
nxsl_h3_p3_: { /* original PC 3 */
nxsl_b_[6] = nxsl_n_[5] < nxsl_n_[0];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_p4_;
}
nxsl_h3_p4_: { /* original PC 4 */
NX_TICK();
if (!(nxsl_b_[6])) {
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p17_;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
nxsl_b_[7] = nxsl_n_[5] < (double)(2);
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: { /* original PC 6 */
NX_TICK();
if (!(nxsl_b_[7])) {
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p11_;
}
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L7;
}
nxsl_n_[8] = nxsl_result_;
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[8];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L8;
}
nxsl_n_[9] = nxsl_result_;
nxsl_tag_[9] = 1;
nxsl_dirty_[9] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[9];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L9;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_p10_;
}
nxsl_h3_p10_: { /* original PC 10 */
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[8] = nxsl_result_;
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[8];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L12;
}
nxsl_n_[9] = nxsl_result_;
nxsl_tag_[9] = 1;
nxsl_dirty_[9] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p13_;
}
nxsl_h3_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[3] - nxsl_n_[9];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L13;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p14_: { /* original PC 14 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[2];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L14;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_p15_;
}
nxsl_h3_p15_: { /* original PC 15 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L15;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(15);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(15);
#endif
goto nxsl_h3_p16_;
}
nxsl_h3_p16_: { /* original PC 16 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
NX_EXIT(16, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(16);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(16);
#endif
goto nxsl_h3_p3_;
}
nxsl_h3_p17_: { /* original PC 17 */
#ifdef BENDER_NATIVE_SCALAR_TAIL_HOOK
BENDER_NATIVE_SCALAR_TAIL_HOOK(17);
#endif
nxsl_b_[6] = nxsl_n_[3] > nxsl_n_[1];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(17);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(17);
#endif
goto nxsl_h3_p18_;
}
nxsl_h3_p18_: { /* original PC 18 */
NX_TICK();
if (!(nxsl_b_[6])) {
NX_RETIRE(18);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(18);
#endif
goto nxsl_h3_p21_;
}
NX_RETIRE(18);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(18);
#endif
goto nxsl_h3_p19_;
}
nxsl_h3_p19_: { /* original PC 19 */
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[4];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L19;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(19);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(19);
#endif
goto nxsl_h3_p20_;
}
nxsl_h3_p20_: { /* original PC 20 */
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L20;
}
nxsl_h3_p21_: { /* original PC 21 */
double nxsl_result_ = nxsl_n_[3] - nxsl_n_[4];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L21;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(21);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(21);
#endif
goto nxsl_h3_p22_;
}
nxsl_h3_p22_: { /* original PC 22 */
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L22;
}
}
nxsl_h3_generic_:;
#endif
#else
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h3_generic_;
#endif
double nxsl_n_[10] = {0};
int nxsl_b_[10] = {0};
int nxsl_tag_[10] = {0};
int nxsl_dirty_[10] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[5], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[4] = 1;
nxsl_n_[5] = bender_unwrap_number(s[5]);
if (!isfinite(nxsl_n_[5])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[5] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(3);
#endif
goto nxsl_h3_p3_;
nxsl_h3_p3_: { /* original PC 3 */
nxsl_b_[6] = nxsl_n_[5] < nxsl_n_[0];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_p4_;
}
nxsl_h3_p4_: { /* original PC 4 */
NX_TICK();
if (!(nxsl_b_[6])) {
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L17;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
nxsl_b_[7] = nxsl_n_[5] < (double)(2);
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: { /* original PC 6 */
NX_TICK();
if (!(nxsl_b_[7])) {
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p11_;
}
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L7;
}
nxsl_n_[8] = nxsl_result_;
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[8];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L8;
}
nxsl_n_[9] = nxsl_result_;
nxsl_tag_[9] = 1;
nxsl_dirty_[9] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[9];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L9;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_p10_;
}
nxsl_h3_p10_: { /* original PC 10 */
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[8] = nxsl_result_;
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[8];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L12;
}
nxsl_n_[9] = nxsl_result_;
nxsl_tag_[9] = 1;
nxsl_dirty_[9] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p13_;
}
nxsl_h3_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[3] - nxsl_n_[9];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L13;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p14_: { /* original PC 14 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[2];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L14;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_p15_;
}
nxsl_h3_p15_: { /* original PC 15 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L15;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(15);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(15);
#endif
goto nxsl_h3_p16_;
}
nxsl_h3_p16_: { /* original PC 16 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
NX_EXIT(16, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(16);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(16);
#endif
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
#endif
#endif

NX_TICK();
NX_NUM(5,3);
NX_NUM(0,3);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L17;
}
L5:;
NX_TICK();
NX_NUM(5,5);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[5]) < (double)(2));
L6:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L11;
}
L7:;
NX_TICK();
NX_NUM(5,7);
s[8] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L8:;
NX_TICK();
NX_NUM(4,8);
NX_NUM(8,8);
s[9] = bender_wrap_number(bender_unwrap_number(s[4]) * bender_unwrap_number(s[8]));
L9:;
NX_TICK();
NX_NUM(3,9);
NX_NUM(9,9);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[9]));
L10:;
NX_TICK();
goto L14;
L11:;
NX_TICK();
NX_NUM(5,11);
s[8] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L12:;
NX_TICK();
NX_NUM(4,12);
NX_NUM(8,12);
s[9] = bender_wrap_number(bender_unwrap_number(s[4]) * bender_unwrap_number(s[8]));
L13:;
NX_TICK();
NX_NUM(3,13);
NX_NUM(9,13);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) - bender_unwrap_number(s[9]));
L14:;
NX_TICK();
NX_NUM(4,14);
NX_NUM(2,14);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[2]));
L15:;
NX_TICK();
NX_NUM(5,15);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L16:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(16,BENDER_NATIVE_INTERRUPT);
goto L3;
L17:;
NX_TICK();
NX_NUM(3,17);
NX_NUM(1,17);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[3]) > bender_unwrap_number(s[1]));
L18:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L21;
}
L19:;
NX_TICK();
NX_NUM(3,19);
NX_NUM(4,19);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[4]));
L20:;
NX_BOUNDARY(20);
L21:;
NX_TICK();
NX_NUM(3,21);
NX_NUM(4,21);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) - bender_unwrap_number(s[4]));
L22:;
NX_BOUNDARY(22);
#undef NX_NUM
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_RETIRE
#undef NX_COMMIT_NONE
#undef NX_ARRAY_PUT
#undef NX_BUFFER_PUT
#undef NX_TABLE_PUT
#undef NX_ENTRY
#undef NX_EDGE
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_801_code = {nx_801,nx_801_words,nx_801_constants,nx_801_mask,23,10,3,3,3,1625030656,0,1};

