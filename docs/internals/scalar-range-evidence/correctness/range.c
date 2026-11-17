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
static BENDER_THREAD_LOCAL uint64_t nx_300_entries, nx_300_edges, nx_300_fallbacks, nx_300_ops, nx_300_vmexits, nx_300_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_300_retired[14];
static BENDER_THREAD_LOCAL uint8_t nx_300_retired_overflow[14];
#endif
static const uint32_t nx_300_words[] = {555,811,197667,656414,50529572,263454,16975370,100794886,796,16975370,100794888,16974597,4294964764,515};
static const BenderNativeConstant nx_300_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_300_mask[] = {0x0000000000003fff};
static BenderNativeStep nx_300(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_300_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_300_edges += nxl_edges_; nx_300_fallbacks += nxl_fallbacks_; nx_300_ops += nxl_ops_; nx_300_vmexits += nxl_vmexits_; nx_300_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_300_retired[K] == UINT64_MAX) nx_300_retired_overflow[K] = 1; else nx_300_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h2_generic_;
#endif
double nxsl_n_[7] = {0};
int nxsl_b_[7] = {0};
int nxsl_tag_[7] = {0};
int nxsl_dirty_[7] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h2_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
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
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(2);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 11 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[3] >= 0.0 && nxsl_n_[3] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(11);
#endif
goto nxsl_h2_fast_p2_;
}
#endif
goto nxsl_h2_p2_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h2_fast_p2_: { /* original PC 2 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h2_fast_p3_;
}
nxsl_h2_fast_p3_: { /* original PC 3 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L13;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h2_fast_p4_;
}
nxsl_h2_fast_p4_: { /* original PC 4 */
nxsl_b_[5] = nxsl_n_[3] < (double)(3);
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h2_fast_p5_;
}
nxsl_h2_fast_p5_: { /* original PC 5 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_fast_p9_;
}
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_fast_p6_;
}
nxsl_h2_fast_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L6;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h2_fast_p7_;
}
nxsl_h2_fast_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[6];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L7;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h2_fast_p8_;
}
nxsl_h2_fast_p8_: { /* original PC 8 */
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h2_fast_p11_;
}
nxsl_h2_fast_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L9;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h2_fast_p10_;
}
nxsl_h2_fast_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[6];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L10;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h2_fast_p11_;
}
nxsl_h2_fast_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h2_fast_p12_;
}
nxsl_h2_fast_p12_: { /* original PC 12 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(12, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h2_fast_p2_;
}
#endif
nxsl_h2_p2_: { /* original PC 2 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h2_p3_;
}
nxsl_h2_p3_: { /* original PC 3 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L13;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h2_p4_;
}
nxsl_h2_p4_: { /* original PC 4 */
nxsl_b_[5] = nxsl_n_[3] < (double)(3);
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h2_p5_;
}
nxsl_h2_p5_: { /* original PC 5 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_p9_;
}
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h2_p6_;
}
nxsl_h2_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L6;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h2_p7_;
}
nxsl_h2_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[6];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L7;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h2_p8_;
}
nxsl_h2_p8_: { /* original PC 8 */
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h2_p11_;
}
nxsl_h2_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L9;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h2_p10_;
}
nxsl_h2_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[6];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L10;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h2_p11_;
}
nxsl_h2_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L11;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h2_p12_;
}
nxsl_h2_p12_: { /* original PC 12 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(12, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h2_p2_;
}
}
nxsl_h2_generic_:;
#endif

NX_TICK();
NX_NUM(3,2);
NX_NUM(0,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L13;
}
L4:;
NX_TICK();
NX_NUM(3,4);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(3));
L5:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L9;
}
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(1,6);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(6,7);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[6]));
L8:;
NX_TICK();
goto L11;
L9:;
NX_TICK();
NX_NUM(3,9);
NX_NUM(1,9);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L10:;
NX_TICK();
NX_NUM(2,10);
NX_NUM(6,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[6]));
L11:;
NX_TICK();
NX_NUM(3,11);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L12:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(12,BENDER_NATIVE_INTERRUPT);
goto L2;
L13:;
NX_BOUNDARY(13);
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
static const BenderNativeCode nx_300_code = {nx_300,nx_300_words,nx_300_constants,nx_300_mask,14,7,2,2,2,1625030656,0,1};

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
static BENDER_THREAD_LOCAL uint64_t nx_301_entries, nx_301_edges, nx_301_fallbacks, nx_301_ops, nx_301_vmexits, nx_301_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_301_retired[18];
static BENDER_THREAD_LOCAL uint8_t nx_301_retired_overflow[18];
#endif
static const uint32_t nx_301_words[] = {555,811,1067,197923,787742,50529828,329246,16975626,117703686,50463238,1052,16975626,117703688,50463240,16974597,4294964252,33817862,1283};
static const BenderNativeConstant nx_301_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_301_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_301(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_301_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_301_edges += nxl_edges_; nx_301_fallbacks += nxl_fallbacks_; nx_301_ops += nxl_ops_; nx_301_vmexits += nxl_vmexits_; nx_301_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_301_retired[K] == UINT64_MAX) nx_301_retired_overflow[K] = 1; else nx_301_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h3_generic_;
#endif
double nxsl_n_[8] = {0};
int nxsl_b_[8] = {0};
int nxsl_tag_[8] = {0};
int nxsl_dirty_[8] = {0};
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
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(3);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 14 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[3] >= 0.0 && nxsl_n_[3] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(14);
#endif
goto nxsl_h3_fast_p3_;
}
#endif
goto nxsl_h3_p3_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h3_fast_p3_: { /* original PC 3 */
nxsl_b_[5] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_fast_p4_;
}
nxsl_h3_fast_p4_: { /* original PC 4 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L16;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_fast_p5_;
}
nxsl_h3_fast_p5_: { /* original PC 5 */
nxsl_b_[6] = nxsl_n_[3] < (double)(3);
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_fast_p6_;
}
nxsl_h3_fast_p6_: { /* original PC 6 */
NX_TICK();
if (!(nxsl_b_[6])) {
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_fast_p11_;
}
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_fast_p7_;
}
nxsl_h3_fast_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L7;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_fast_p8_;
}
nxsl_h3_fast_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L8;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_fast_p9_;
}
nxsl_h3_fast_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[3];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_fast_p10_;
}
nxsl_h3_fast_p10_: { /* original PC 10 */
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_fast_p14_;
}
nxsl_h3_fast_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_fast_p12_;
}
nxsl_h3_fast_p12_: { /* original PC 12 */
double nxsl_result_ = nxsl_n_[4] - nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_fast_p13_;
}
nxsl_h3_fast_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[3];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_fast_p14_;
}
nxsl_h3_fast_p14_: { /* original PC 14 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_fast_p15_;
}
nxsl_h3_fast_p15_: { /* original PC 15 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(15, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(15);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(15);
#endif
goto nxsl_h3_fast_p3_;
}
#endif
nxsl_h3_p3_: { /* original PC 3 */
nxsl_b_[5] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_p4_;
}
nxsl_h3_p4_: { /* original PC 4 */
NX_TICK();
if (!(nxsl_b_[5])) {
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L16;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
nxsl_b_[6] = nxsl_n_[3] < (double)(3);
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: { /* original PC 6 */
NX_TICK();
if (!(nxsl_b_[6])) {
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
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L7;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L8;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[3];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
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
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
double nxsl_result_ = nxsl_n_[4] - nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p13_;
}
nxsl_h3_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[3];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p14_: { /* original PC 14 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_p15_;
}
nxsl_h3_p15_: { /* original PC 15 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(15, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(15);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(15);
#endif
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
#endif

NX_TICK();
NX_NUM(3,3);
NX_NUM(0,3);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L16;
}
L5:;
NX_TICK();
NX_NUM(3,5);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(3));
L6:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L11;
}
L7:;
NX_TICK();
NX_NUM(3,7);
NX_NUM(1,7);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L8:;
NX_TICK();
NX_NUM(4,8);
NX_NUM(7,8);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[7]));
L9:;
NX_TICK();
NX_NUM(2,9);
NX_NUM(3,9);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[3]));
L10:;
NX_TICK();
goto L14;
L11:;
NX_TICK();
NX_NUM(3,11);
NX_NUM(1,11);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L12:;
NX_TICK();
NX_NUM(4,12);
NX_NUM(7,12);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) - bender_unwrap_number(s[7]));
L13:;
NX_TICK();
NX_NUM(2,13);
NX_NUM(3,13);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[3]));
L14:;
NX_TICK();
NX_NUM(3,14);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L15:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(15,BENDER_NATIVE_INTERRUPT);
goto L3;
L16:;
NX_TICK();
NX_NUM(4,16);
NX_NUM(2,16);
s[5] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[2]));
L17:;
NX_BOUNDARY(17);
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
static const BenderNativeCode nx_301_code = {nx_301,nx_301_words,nx_301_constants,nx_301_mask,18,8,2,2,2,1625030656,0,1};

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
static BENDER_THREAD_LOCAL uint64_t nx_302_entries, nx_302_edges, nx_302_fallbacks, nx_302_ops, nx_302_vmexits, nx_302_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_302_retired[16];
static BENDER_THREAD_LOCAL uint8_t nx_302_retired_overflow[16];
#endif
static const uint32_t nx_302_words[] = {66331,1067,1323,329251,722462,50661130,460827,33884451,198942,134480902,540,134480904,66331,17106181,4294964508,1027};
static const BenderNativeConstant nx_302_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_302_mask[] = {0x000000000000ffff};
static BenderNativeStep nx_302(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_302_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_302_edges += nxl_edges_; nx_302_fallbacks += nxl_fallbacks_; nx_302_ops += nxl_ops_; nx_302_vmexits += nxl_vmexits_; nx_302_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_302_retired[K] == UINT64_MAX) nx_302_retired_overflow[K] = 1; else nx_302_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[3] = s[1]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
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
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 13 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[5] >= 0.0 && nxsl_n_[5] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(13);
#endif
goto nxsl_h3_fast_p3_;
}
#endif
goto nxsl_h3_p3_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h3_fast_p3_: { /* original PC 3 */
nxsl_b_[6] = nxsl_n_[5] < nxsl_n_[0];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_fast_p4_;
}
nxsl_h3_fast_p4_: { /* original PC 4 */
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
goto L15;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_fast_p5_;
}
nxsl_h3_fast_p5_: { /* original PC 5 */
double nxsl_result_ = nxsl_n_[5] * nxsl_n_[3];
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
goto nxsl_h3_fast_p6_;
}
nxsl_h3_fast_p6_: { /* original PC 6 */
nxsl_n_[8] = nxsl_n_[7];
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_fast_p7_;
}
nxsl_h3_fast_p7_: { /* original PC 7 */
nxsl_b_[9] = nxsl_n_[5] < nxsl_n_[2];
nxsl_tag_[9] = 2;
nxsl_dirty_[9] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_fast_p8_;
}
nxsl_h3_fast_p8_: { /* original PC 8 */
NX_TICK();
if (!(nxsl_b_[9])) {
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_fast_p11_;
}
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_fast_p9_;
}
nxsl_h3_fast_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[8];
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
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_fast_p10_;
}
nxsl_h3_fast_p10_: { /* original PC 10 */
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_fast_p12_;
}
nxsl_h3_fast_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[4] - nxsl_n_[8];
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
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_fast_p12_;
}
nxsl_h3_fast_p12_: { /* original PC 12 */
nxsl_n_[3] = nxsl_n_[1];
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_fast_p13_;
}
nxsl_h3_fast_p13_: { /* original PC 13 */
double nxsl_result_ = nxsl_n_[5] + (double)(1);
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_fast_p14_;
}
nxsl_h3_fast_p14_: { /* original PC 14 */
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
NX_EXIT(14, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_fast_p3_;
}
#endif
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
goto L15;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
double nxsl_result_ = nxsl_n_[5] * nxsl_n_[3];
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
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: { /* original PC 6 */
nxsl_n_[8] = nxsl_n_[7];
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: { /* original PC 7 */
nxsl_b_[9] = nxsl_n_[5] < nxsl_n_[2];
nxsl_tag_[9] = 2;
nxsl_dirty_[9] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
NX_TICK();
if (!(nxsl_b_[9])) {
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p11_;
}
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[8];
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
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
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
goto nxsl_h3_p12_;
}
nxsl_h3_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[4] - nxsl_n_[8];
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
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
nxsl_n_[3] = nxsl_n_[1];
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p13_;
}
nxsl_h3_p13_: { /* original PC 13 */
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
goto L13;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h3_p14_;
}
nxsl_h3_p14_: { /* original PC 14 */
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
NX_EXIT(14, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(14);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(14);
#endif
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
#endif

NX_TICK();
NX_NUM(5,3);
NX_NUM(0,3);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L15;
}
L5:;
NX_TICK();
NX_NUM(5,5);
NX_NUM(3,5);
s[7] = bender_wrap_number(bender_unwrap_number(s[5]) * bender_unwrap_number(s[3]));
L6:;
NX_TICK();
s[8] = s[7]; NX_RETIRE(6);
L7:;
NX_TICK();
NX_NUM(5,7);
NX_NUM(2,7);
s[9] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[2]));
L8:;
NX_TICK();
if (!bender_truthy(s[9])) {
goto L11;
}
L9:;
NX_TICK();
NX_NUM(4,9);
NX_NUM(8,9);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[8]));
L10:;
NX_TICK();
goto L12;
L11:;
NX_TICK();
NX_NUM(4,11);
NX_NUM(8,11);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) - bender_unwrap_number(s[8]));
L12:;
NX_TICK();
s[3] = s[1]; NX_RETIRE(12);
L13:;
NX_TICK();
NX_NUM(5,13);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L14:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(14,BENDER_NATIVE_INTERRUPT);
goto L3;
L15:;
NX_BOUNDARY(15);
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
static const BenderNativeCode nx_302_code = {nx_302,nx_302_words,nx_302_constants,nx_302_mask,16,10,3,3,3,1625030656,0,1};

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
static BENDER_THREAD_LOCAL uint64_t nx_303_entries, nx_303_edges, nx_303_fallbacks, nx_303_ops, nx_303_vmexits, nx_303_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_303_retired[17];
static BENDER_THREAD_LOCAL uint8_t nx_303_retired_overflow[17];
#endif
static const uint32_t nx_303_words[] = {131867,1067,1323,263715,591390,50595620,263966,17040138,67437830,540,67437832,17040389,4294965020,1572,132638,771,1283};
static const BenderNativeConstant nx_303_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_303_mask[] = {0x0000000000001fff};
static BenderNativeStep nx_303(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_303_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_303_edges += nxl_edges_; nx_303_fallbacks += nxl_fallbacks_; nx_303_ops += nxl_ops_; nx_303_vmexits += nxl_vmexits_; nx_303_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_303_retired[K] == UINT64_MAX) nx_303_retired_overflow[K] = 1; else nx_303_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[3] = s[2]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h3_generic_;
#endif
double nxsl_n_[8] = {0};
int nxsl_b_[8] = {0};
int nxsl_tag_[8] = {0};
int nxsl_dirty_[8] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h3_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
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
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!isfinite(nxsl_n_[4])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[4] = 1;
nxsl_n_[5] = bender_unwrap_number(s[5]);
if (!isfinite(nxsl_n_[5])) { NX_FALLBACK(); goto nxsl_h3_generic_; }
nxsl_tag_[5] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(3);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 11 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[4] >= 0.0 && nxsl_n_[4] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(11);
#endif
goto nxsl_h3_fast_p3_;
}
#endif
goto nxsl_h3_p3_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h3_fast_p3_: { /* original PC 3 */
nxsl_b_[6] = nxsl_n_[4] < nxsl_n_[0];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h3_fast_p4_;
}
nxsl_h3_fast_p4_: { /* original PC 4 */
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
goto L13;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_fast_p5_;
}
nxsl_h3_fast_p5_: { /* original PC 5 */
nxsl_b_[7] = nxsl_n_[4] < (double)(3);
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h3_fast_p6_;
}
nxsl_h3_fast_p6_: { /* original PC 6 */
NX_TICK();
if (!(nxsl_b_[7])) {
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_fast_p10_;
}
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_fast_p7_;
}
nxsl_h3_fast_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[1];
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
goto L7;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_fast_p8_;
}
nxsl_h3_fast_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[5] + nxsl_n_[4];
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
goto L8;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_fast_p9_;
}
nxsl_h3_fast_p9_: { /* original PC 9 */
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_fast_p11_;
}
nxsl_h3_fast_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[5] - nxsl_n_[4];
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
goto L10;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_fast_p11_;
}
nxsl_h3_fast_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[4] + (double)(1);
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_fast_p12_;
}
nxsl_h3_fast_p12_: { /* original PC 12 */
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
NX_EXIT(12, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_fast_p3_;
}
#endif
nxsl_h3_p3_: { /* original PC 3 */
nxsl_b_[6] = nxsl_n_[4] < nxsl_n_[0];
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
goto L13;
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: { /* original PC 5 */
nxsl_b_[7] = nxsl_n_[4] < (double)(3);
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
goto nxsl_h3_p10_;
}
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[1];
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
goto L7;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[5] + nxsl_n_[4];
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
goto L8;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: { /* original PC 9 */
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h3_p11_;
}
nxsl_h3_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[5] - nxsl_n_[4];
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
goto L10;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h3_p11_;
}
nxsl_h3_p11_: { /* original PC 11 */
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
goto L11;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: { /* original PC 12 */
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
NX_EXIT(12, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
#endif

NX_TICK();
NX_NUM(4,3);
NX_NUM(0,3);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L13;
}
L5:;
NX_TICK();
NX_NUM(4,5);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[4]) < (double)(3));
L6:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L10;
}
L7:;
NX_TICK();
NX_NUM(4,7);
NX_NUM(1,7);
s[3] = bender_wrap_number(bender_unwrap_number(s[4]) * bender_unwrap_number(s[1]));
L8:;
NX_TICK();
NX_NUM(5,8);
NX_NUM(4,8);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + bender_unwrap_number(s[4]));
L9:;
NX_TICK();
goto L11;
L10:;
NX_TICK();
NX_NUM(5,10);
NX_NUM(4,10);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) - bender_unwrap_number(s[4]));
L11:;
NX_TICK();
NX_NUM(4,11);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L12:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(12,BENDER_NATIVE_INTERRUPT);
goto L3;
L13:;
NX_TICK();
NX_NUM(0,13);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[0]) < (double)(0));
L14:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L16;
}
L15:;
NX_BOUNDARY(15);
L16:;
NX_BOUNDARY(16);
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
static const BenderNativeCode nx_303_code = {nx_303,nx_303_words,nx_303_constants,nx_303_mask,17,8,3,3,3,1625030656,0,1};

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
static BENDER_THREAD_LOCAL uint64_t nx_304_entries, nx_304_edges, nx_304_fallbacks, nx_304_ops, nx_304_vmexits, nx_304_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_304_retired[11];
static BENDER_THREAD_LOCAL uint8_t nx_304_retired_overflow[11];
#endif
static const uint32_t nx_304_words[] = {198691,591902,393498,395035,460570,460571,117638410,84017670,16974597,4294965020,515};
static const BenderNativeConstant nx_304_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_304_mask[] = {0x00000000000007ff};
static BenderNativeStep nx_304(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_304_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_304_edges += nxl_edges_; nx_304_fallbacks += nxl_fallbacks_; nx_304_ops += nxl_ops_; nx_304_vmexits += nxl_vmexits_; nx_304_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_304_retired[K] == UINT64_MAX) nx_304_retired_overflow[K] = 1; else nx_304_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[9] = {0};
int nxsl_b_[9] = {0};
int nxsl_tag_[9] = {0};
int nxsl_dirty_[9] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 8 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[3] >= 0.0 && nxsl_n_[3] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(8);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
goto nxsl_h0_p0_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h0_fast_p0_: { /* original PC 0 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_fast_p1_;
}
nxsl_h0_fast_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[8])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L10;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_fast_p2_;
}
nxsl_h0_fast_p2_: { /* original PC 2 */
nxsl_n_[6] = nxsl_n_[1];
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_fast_p3_;
}
nxsl_h0_fast_p3_: { /* original PC 3 */
nxsl_n_[7] = nxsl_n_[6];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_fast_p4_;
}
nxsl_h0_fast_p4_: { /* original PC 4 */
nxsl_n_[7] = nxsl_n_[7];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_fast_p5_;
}
nxsl_h0_fast_p5_: { /* original PC 5 */
nxsl_n_[7] = nxsl_n_[7];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_fast_p6_;
}
nxsl_h0_fast_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L6;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h0_fast_p7_;
}
nxsl_h0_fast_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[5];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L7;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h0_fast_p8_;
}
nxsl_h0_fast_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h0_fast_p9_;
}
nxsl_h0_fast_p9_: { /* original PC 9 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
NX_EXIT(9, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[8])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L10;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
nxsl_n_[6] = nxsl_n_[1];
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
nxsl_n_[7] = nxsl_n_[6];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
nxsl_n_[7] = nxsl_n_[7];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p5_;
}
nxsl_h0_p5_: { /* original PC 5 */
nxsl_n_[7] = nxsl_n_[7];
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_p6_;
}
nxsl_h0_p6_: { /* original PC 6 */
double nxsl_result_ = nxsl_n_[3] * nxsl_n_[7];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L6;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h0_p7_;
}
nxsl_h0_p7_: { /* original PC 7 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[5];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L7;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h0_p8_;
}
nxsl_h0_p8_: { /* original PC 8 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L8;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h0_p9_;
}
nxsl_h0_p9_: { /* original PC 9 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
NX_EXIT(9, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L10;
}
L2:;
NX_TICK();
s[6] = s[1]; NX_RETIRE(2);
L3:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(3);
L4:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(4);
L5:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(5);
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(7,6);
s[5] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[7]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(5,7);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[5]));
L8:;
NX_TICK();
NX_NUM(3,8);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L9:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(9,BENDER_NATIVE_INTERRUPT);
goto L0;
L10:;
NX_BOUNDARY(10);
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
static const BenderNativeCode nx_304_code = {nx_304,nx_304_words,nx_304_constants,nx_304_mask,11,9,2,2,2,0,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_305_entries, nx_305_edges, nx_305_fallbacks, nx_305_ops, nx_305_vmexits, nx_305_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_305_retired[15];
static BENDER_THREAD_LOCAL uint8_t nx_305_retired_overflow[15];
#endif
static const uint32_t nx_305_words[] = {198691,854046,1577,67103,1576,67104,395035,460570,1577,395035,16908806,16974597,198691,4294117405,515};
static const BenderNativeConstant nx_305_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_305_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_305(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_305_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_305_edges += nxl_edges_; nx_305_fallbacks += nxl_fallbacks_; nx_305_ops += nxl_ops_; nx_305_vmexits += nxl_vmexits_; nx_305_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_305_retired[K] == UINT64_MAX) nx_305_retired_overflow[K] = 1; else nx_305_retired[K]++; } while (0)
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
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[9] = {0};
int nxsl_b_[9] = {0};
int nxsl_tag_[9] = {0};
int nxsl_dirty_[9] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 11 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[3] >= 0.0 && nxsl_n_[3] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(11);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
goto nxsl_h0_p0_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h0_fast_p0_: { /* original PC 0 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_fast_p1_;
}
nxsl_h0_fast_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[8])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L14;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_fast_p2_;
}
nxsl_h0_fast_p2_: { /* original PC 2 */
nxsl_b_[6] = 1;
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_fast_p3_;
}
nxsl_h0_fast_p3_: { /* original PC 3 */
NX_TICK();
if (0) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_fast_p4_;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_fast_p4_;
}
nxsl_h0_fast_p4_: { /* original PC 4 */
nxsl_tag_[6] = 3;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_fast_p5_;
}
nxsl_h0_fast_p5_: { /* original PC 5 */
NX_TICK();
if (0) {
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_fast_p6_;
}
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_fast_p6_;
}
nxsl_h0_fast_p6_: { /* original PC 6 */
nxsl_tag_[7] = 3;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h0_fast_p7_;
}
nxsl_h0_fast_p7_: { /* original PC 7 */
nxsl_tag_[7] = 3;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h0_fast_p8_;
}
nxsl_h0_fast_p8_: { /* original PC 8 */
nxsl_b_[6] = 1;
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h0_fast_p9_;
}
nxsl_h0_fast_p9_: { /* original PC 9 */
nxsl_b_[7] = nxsl_b_[6];
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h0_fast_p10_;
}
nxsl_h0_fast_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L10;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h0_fast_p11_;
}
nxsl_h0_fast_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h0_fast_p12_;
}
nxsl_h0_fast_p12_: { /* original PC 12 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h0_fast_p13_;
}
nxsl_h0_fast_p13_: { /* original PC 13 */
NX_TICK();
if (nxsl_b_[8]) {
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
NX_EXIT(13, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h0_fast_p0_;
}
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L14;
}
#endif
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[8])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L14;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
nxsl_b_[6] = 1;
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
NX_TICK();
if (0) {
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
nxsl_tag_[6] = 3;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p5_;
}
nxsl_h0_p5_: { /* original PC 5 */
NX_TICK();
if (0) {
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_p6_;
}
NX_RETIRE(5);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(5);
#endif
goto nxsl_h0_p6_;
}
nxsl_h0_p6_: { /* original PC 6 */
nxsl_tag_[7] = 3;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(6);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(6);
#endif
goto nxsl_h0_p7_;
}
nxsl_h0_p7_: { /* original PC 7 */
nxsl_tag_[7] = 3;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(7);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(7);
#endif
goto nxsl_h0_p8_;
}
nxsl_h0_p8_: { /* original PC 8 */
nxsl_b_[6] = 1;
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
NX_TICK();
NX_RETIRE(8);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(8);
#endif
goto nxsl_h0_p9_;
}
nxsl_h0_p9_: { /* original PC 9 */
nxsl_b_[7] = nxsl_b_[6];
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
NX_TICK();
NX_RETIRE(9);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(9);
#endif
goto nxsl_h0_p10_;
}
nxsl_h0_p10_: { /* original PC 10 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L10;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(10);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(10);
#endif
goto nxsl_h0_p11_;
}
nxsl_h0_p11_: { /* original PC 11 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L11;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(11);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(11);
#endif
goto nxsl_h0_p12_;
}
nxsl_h0_p12_: { /* original PC 12 */
nxsl_b_[8] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[8] = 2;
nxsl_dirty_[8] = 1;
NX_TICK();
NX_RETIRE(12);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(12);
#endif
goto nxsl_h0_p13_;
}
nxsl_h0_p13_: { /* original PC 13 */
NX_TICK();
if (nxsl_b_[8]) {
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
NX_EXIT(13, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
goto nxsl_h0_p0_;
}
NX_RETIRE(13);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(13);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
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
goto L14;
}
}
nxsl_h0_generic_:;
#endif

NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L14;
}
L2:;
NX_TICK();
s[6] = bender_wrap_true(); NX_RETIRE(2);
L3:;
NX_TICK();
if (bender_checktype(s[6], BENDER_NIL)) {
goto L4;
}
L4:;
NX_TICK();
s[6] = bender_wrap_nil(); NX_RETIRE(4);
L5:;
NX_TICK();
if (!bender_checktype(s[6], BENDER_NIL)) {
goto L6;
}
L6:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(6);
L7:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(7);
L8:;
NX_TICK();
s[6] = bender_wrap_true(); NX_RETIRE(8);
L9:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(9);
L10:;
NX_TICK();
NX_NUM(2,10);
NX_NUM(1,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L11:;
NX_TICK();
NX_NUM(3,11);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L12:;
NX_TICK();
NX_NUM(3,12);
NX_NUM(0,12);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L13:;
NX_TICK();
if (bender_truthy(s[8])) {
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(13,BENDER_NATIVE_INTERRUPT);
goto L0;
}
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
static const BenderNativeCode nx_305_code = {nx_305,nx_305_words,nx_305_constants,nx_305_mask,15,9,2,2,2,0,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_306_entries, nx_306_edges, nx_306_fallbacks, nx_306_ops, nx_306_vmexits, nx_306_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_306_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_306_retired_overflow[6];
#endif
static const uint32_t nx_306_words[] = {197667,263198,16908806,16974597,4294966300,515};
static const BenderNativeConstant nx_306_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_306_mask[] = {0x000000000000003f};
static BenderNativeStep nx_306(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_306_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_306_edges += nxl_edges_; nx_306_fallbacks += nxl_fallbacks_; nx_306_ops += nxl_ops_; nx_306_vmexits += nxl_vmexits_; nx_306_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_306_retired[K] == UINT64_MAX) nx_306_retired_overflow[K] = 1; else nx_306_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[5] = {0};
int nxsl_b_[5] = {0};
int nxsl_tag_[5] = {0};
int nxsl_dirty_[5] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 3 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[3] >= 0.0 && nxsl_n_[3] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(3);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
goto nxsl_h0_p0_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h0_fast_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_fast_p1_;
}
nxsl_h0_fast_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_fast_p2_;
}
nxsl_h0_fast_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_fast_p3_;
}
nxsl_h0_fast_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_fast_p4_;
}
nxsl_h0_fast_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] + nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L3;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
L5:;
NX_BOUNDARY(5);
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
static const BenderNativeCode nx_306_code = {nx_306,nx_306_words,nx_306_constants,nx_306_mask,6,5,2,2,2,0,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_307_entries, nx_307_edges, nx_307_fallbacks, nx_307_ops, nx_307_vmexits, nx_307_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_307_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_307_retired_overflow[6];
#endif
static const uint32_t nx_307_words[] = {197667,263198,16908808,16974597,4294966300,515};
static const BenderNativeConstant nx_307_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_307_mask[] = {0x000000000000003f};
static BenderNativeStep nx_307(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_307_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_307_edges += nxl_edges_; nx_307_fallbacks += nxl_fallbacks_; nx_307_ops += nxl_ops_; nx_307_vmexits += nxl_vmexits_; nx_307_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_307_retired[K] == UINT64_MAX) nx_307_retired_overflow[K] = 1; else nx_307_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[5] = {0};
int nxsl_b_[5] = {0};
int nxsl_tag_[5] = {0};
int nxsl_dirty_[5] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 3 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[3] >= 0.0 && nxsl_n_[3] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(3);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
goto nxsl_h0_p0_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h0_fast_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_fast_p1_;
}
nxsl_h0_fast_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_fast_p2_;
}
nxsl_h0_fast_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_fast_p3_;
}
nxsl_h0_fast_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_fast_p4_;
}
nxsl_h0_fast_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] - nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L3;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
L5:;
NX_BOUNDARY(5);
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
static const BenderNativeCode nx_307_code = {nx_307,nx_307_words,nx_307_constants,nx_307_mask,6,5,2,2,2,0,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_308_entries, nx_308_edges, nx_308_fallbacks, nx_308_ops, nx_308_vmexits, nx_308_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_308_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_308_retired_overflow[6];
#endif
static const uint32_t nx_308_words[] = {197667,263198,16908810,16974597,4294966300,515};
static const BenderNativeConstant nx_308_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_308_mask[] = {0x000000000000003f};
static BenderNativeStep nx_308(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_308_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_308_edges += nxl_edges_; nx_308_fallbacks += nxl_fallbacks_; nx_308_ops += nxl_ops_; nx_308_vmexits += nxl_vmexits_; nx_308_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_308_retired[K] == UINT64_MAX) nx_308_retired_overflow[K] = 1; else nx_308_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_SCALAR_LOOP) || BENDER_NATIVE_SCALAR_LOOP)
{
#ifdef NX_SCALAR_LOOP_ENTER
if (!NX_SCALAR_LOOP_ENTER()) goto nxsl_h0_generic_;
#endif
double nxsl_n_[5] = {0};
int nxsl_b_[5] = {0};
int nxsl_tag_[5] = {0};
int nxsl_dirty_[5] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[1], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!isfinite(nxsl_n_[0])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[1] = bender_unwrap_number(s[1]);
if (!isfinite(nxsl_n_[1])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[1] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!isfinite(nxsl_n_[2])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!isfinite(nxsl_n_[3])) { NX_FALLBACK(); goto nxsl_h0_generic_; }
nxsl_tag_[3] = 1;
#ifdef BENDER_NATIVE_SCALAR_LOOP_HOOK
BENDER_NATIVE_SCALAR_LOOP_HOOK(0);
#endif
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
/* verified scalar range site 3 */
if (
(nxsl_n_[0] >= 0.0 && nxsl_n_[0] <= 2147483646.0)
&& (nxsl_n_[3] >= 0.0 && nxsl_n_[3] <= 2147483647.0)
) {
#ifdef BENDER_NATIVE_SCALAR_RANGE_HOOK
BENDER_NATIVE_SCALAR_RANGE_HOOK(3);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
goto nxsl_h0_p0_;
#if !defined(BENDER_NATIVE_SCALAR_RANGE) || BENDER_NATIVE_SCALAR_RANGE
nxsl_h0_fast_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_fast_p1_;
}
nxsl_h0_fast_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_fast_p2_;
}
nxsl_h0_fast_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_fast_p3_;
}
nxsl_h0_fast_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_fast_p4_;
}
nxsl_h0_fast_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_fast_p0_;
}
#endif
nxsl_h0_p0_: { /* original PC 0 */
nxsl_b_[4] = nxsl_n_[3] < nxsl_n_[0];
nxsl_tag_[4] = 2;
nxsl_dirty_[4] = 1;
NX_TICK();
NX_RETIRE(0);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(0);
#endif
goto nxsl_h0_p1_;
}
nxsl_h0_p1_: { /* original PC 1 */
NX_TICK();
if (!(nxsl_b_[4])) {
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L5;
}
NX_RETIRE(1);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(1);
#endif
goto nxsl_h0_p2_;
}
nxsl_h0_p2_: { /* original PC 2 */
double nxsl_result_ = nxsl_n_[2] * nxsl_n_[1];
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L2;
}
nxsl_n_[2] = nxsl_result_;
nxsl_tag_[2] = 1;
nxsl_dirty_[2] = 1;
NX_TICK();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(2);
#endif
goto nxsl_h0_p3_;
}
nxsl_h0_p3_: { /* original PC 3 */
double nxsl_result_ = nxsl_n_[3] + (double)(1);
if (!isfinite(nxsl_result_)) {
NX_FALLBACK();
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
goto L3;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
NX_TICK();
NX_RETIRE(3);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(3);
#endif
goto nxsl_h0_p4_;
}
nxsl_h0_p4_: { /* original PC 4 */
NX_TICK();
NX_EDGE();
if (bender_native_poll(1)) {
if (nxsl_dirty_[2]) {
  if (nxsl_tag_[2] == 1) s[2] = bender_wrap_number(nxsl_n_[2]);
  else if (nxsl_tag_[2] == 2) s[2] = bender_wrap_boolean(nxsl_b_[2]);
  else s[2] = bender_wrap_nil();
}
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
NX_EXIT(4, BENDER_NATIVE_INTERRUPT);
}
NX_RETIRE(4);
#ifdef BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK
BENDER_NATIVE_SCALAR_LOOP_RETIRE_HOOK(4);
#endif
goto nxsl_h0_p0_;
}
}
nxsl_h0_generic_:;
#endif

NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
L5:;
NX_BOUNDARY(5);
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
static const BenderNativeCode nx_308_code = {nx_308,nx_308_words,nx_308_constants,nx_308_mask,6,5,2,2,2,0,0,1};
