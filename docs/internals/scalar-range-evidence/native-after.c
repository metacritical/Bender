#include <bender.h>
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#ifdef __FAST_MATH__
#error Native kernels require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("fp-contract=off")
#endif

#if defined(BENDER_NANBOX_64) && !defined(BENDER_NATIVE_NO_INLINE_NANBOX)
#define BENDER_NATIVE_INLINE_NANBOX 1
static inline void *nx_nanbox_to_pointer(Bender x) {
    x.i64 &= BENDER_NANBOX_PAYLOADBITS;
    x.u64 <<= BENDER_NANBOX_64_POINTER_SHIFT;
    return x.pointer;
}
static inline Bender nx_nanbox_from_pointer(void *p, uint64_t tagmask) {
    Bender ret;
    ret.pointer = p;
    ret.u64 >>= BENDER_NANBOX_64_POINTER_SHIFT;
    ret.u64 |= tagmask;
    return ret;
}
static inline Bender nx_nanbox_from_cpointer(const void *p, uint64_t tagmask) {
    Bender ret;
    ret.pointer = (void *)p;
    ret.u64 >>= BENDER_NANBOX_64_POINTER_SHIFT;
    ret.u64 |= tagmask;
    return ret;
}
static inline Bender nx_nanbox_from_double(double d) {
    Bender ret;
    ret.number = d;
    return ret;
}
static inline Bender nx_nanbox_from_bits(uint64_t bits) {
    Bender ret;
    ret.u64 = bits;
    return ret;
}
static inline int nx_checkint(Bender x) {
    if (!bender_checktype(x, BENDER_NUMBER)) return 0;
    double dval = bender_unwrap_number(x);
    return bender_checkintrange(dval);
}
#define bender_nanbox_to_pointer(x) nx_nanbox_to_pointer(x)
#define bender_nanbox_from_pointer(p, tagmask) nx_nanbox_from_pointer((p), (tagmask))
#define bender_nanbox_from_cpointer(p, tagmask) nx_nanbox_from_cpointer((p), (tagmask))
#define bender_nanbox_from_double(d) nx_nanbox_from_double(d)
#define bender_nanbox_from_bits(bits) nx_nanbox_from_bits(bits)
#define bender_checkint(x) nx_checkint(x)
#endif
static int nx_s4_pure_cfun(BenderCFunction cf, int32_t argc, const Bender *argv);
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
static BENDER_THREAD_LOCAL uint64_t nx_1_entries, nx_1_edges, nx_1_fallbacks, nx_1_ops, nx_1_vmexits, nx_1_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[14];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[14];
#endif
static const uint32_t nx_1_words[] = {555,811,197667,656414,50529572,263454,16975370,100794886,796,16975370,100794888,16974597,4294964764,515};
static const BenderNativeConstant nx_1_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {0x0000000000003fff};
static BenderNativeStep nx_1(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_1_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_1_edges += nxl_edges_; nx_1_fallbacks += nxl_fallbacks_; nx_1_ops += nxl_ops_; nx_1_vmexits += nxl_vmexits_; nx_1_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_1_retired[K] == UINT64_MAX) nx_1_retired_overflow[K] = 1; else nx_1_retired[K]++; } while (0)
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
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,14,7,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_2_entries, nx_2_edges, nx_2_fallbacks, nx_2_ops, nx_2_vmexits, nx_2_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_2_retired[18];
static BENDER_THREAD_LOCAL uint8_t nx_2_retired_overflow[18];
#endif
static const uint32_t nx_2_words[] = {555,811,1067,197923,787742,50529828,329246,16975626,117703686,50463238,1052,16975626,117703688,50463240,16974597,4294964252,33817862,1283};
static const BenderNativeConstant nx_2_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_2_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_2(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_2_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_2_edges += nxl_edges_; nx_2_fallbacks += nxl_fallbacks_; nx_2_ops += nxl_ops_; nx_2_vmexits += nxl_vmexits_; nx_2_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_2_retired[K] == UINT64_MAX) nx_2_retired_overflow[K] = 1; else nx_2_retired[K]++; } while (0)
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
static const BenderNativeCode nx_2_code = {nx_2,nx_2_words,nx_2_constants,nx_2_mask,18,8,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_3_entries, nx_3_edges, nx_3_fallbacks, nx_3_ops, nx_3_vmexits, nx_3_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_3_retired[16];
static BENDER_THREAD_LOCAL uint8_t nx_3_retired_overflow[16];
#endif
static const uint32_t nx_3_words[] = {66331,1067,1323,329251,722462,50661130,460827,33884451,198942,134480902,540,134480904,66331,17106181,4294964508,1027};
static const BenderNativeConstant nx_3_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_3_mask[] = {0x000000000000ffff};
static BenderNativeStep nx_3(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_3_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_3_edges += nxl_edges_; nx_3_fallbacks += nxl_fallbacks_; nx_3_ops += nxl_ops_; nx_3_vmexits += nxl_vmexits_; nx_3_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_3_retired[K] == UINT64_MAX) nx_3_retired_overflow[K] = 1; else nx_3_retired[K]++; } while (0)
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
static const BenderNativeCode nx_3_code = {nx_3,nx_3_words,nx_3_constants,nx_3_mask,16,10,3,3,3,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_4_entries, nx_4_edges, nx_4_fallbacks, nx_4_ops, nx_4_vmexits, nx_4_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_4_retired[17];
static BENDER_THREAD_LOCAL uint8_t nx_4_retired_overflow[17];
#endif
static const uint32_t nx_4_words[] = {131867,1067,1323,263715,591390,50595620,263966,17040138,67437830,540,67437832,17040389,4294965020,1572,132638,771,1283};
static const BenderNativeConstant nx_4_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_4_mask[] = {0x0000000000001fff};
static BenderNativeStep nx_4(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_4_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_4_edges += nxl_edges_; nx_4_fallbacks += nxl_fallbacks_; nx_4_ops += nxl_ops_; nx_4_vmexits += nxl_vmexits_; nx_4_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_4_retired[K] == UINT64_MAX) nx_4_retired_overflow[K] = 1; else nx_4_retired[K]++; } while (0)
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
static const BenderNativeCode nx_4_code = {nx_4,nx_4_words,nx_4_constants,nx_4_mask,17,8,3,3,3,1625030656,0,1};
static Bender cfun_executor_register(int32_t argc, Bender *argv) {
bender_fixarity(argc,2); BenderFunction *f = bender_getfunction(argv,1);
int ok = 0; switch (bender_getinteger(argv,0)) {
case 1: ok = bender_native_register(f, &nx_1_code); break;
case 2: ok = bender_native_register(f, &nx_2_code); break;
case 3: ok = bender_native_register(f, &nx_3_code); break;
case 4: ok = bender_native_register(f, &nx_4_code); break;
default: break; } if (!ok) fprintf(stderr, "native executor registration refused id=%d\n", (int) bender_getinteger(argv,0));
return bender_wrap_boolean(ok); }
static Bender cfun_executor_stats(int32_t argc, Bender *argv) {
bender_fixarity(argc,1); uint64_t a=0,b=0,c=0,d=0,e=0,g=0; switch(bender_getinteger(argv,0)) {
case 1: a=nx_1_entries; b=nx_1_edges; c=nx_1_fallbacks; d=nx_1_ops; e=nx_1_vmexits; g=nx_1_conts; break;
case 2: a=nx_2_entries; b=nx_2_edges; c=nx_2_fallbacks; d=nx_2_ops; e=nx_2_vmexits; g=nx_2_conts; break;
case 3: a=nx_3_entries; b=nx_3_edges; c=nx_3_fallbacks; d=nx_3_ops; e=nx_3_vmexits; g=nx_3_conts; break;
case 4: a=nx_4_entries; b=nx_4_edges; c=nx_4_fallbacks; d=nx_4_ops; e=nx_4_vmexits; g=nx_4_conts; break;
} Bender *t=bender_tuple_begin(6); t[0]=bender_wrap_number(a); t[1]=bender_wrap_number(b); t[2]=bender_wrap_number(c); t[3]=bender_wrap_number(d); t[4]=bender_wrap_number(e); t[5]=bender_wrap_number(g); return bender_wrap_tuple(bender_tuple_end(t)); }
static Bender cfun_executor_global_stats(int32_t argc, Bender *argv) {
(void)argv; bender_fixarity(argc,0);
Bender *t=bender_tuple_begin(11);
t[0]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTEMPTS));
t[1]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_ATTACHED));
t[2]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_AMBIGUOUS));
t[3]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_ATTACH_NOMATCH));
t[4]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS));
t[5]=bender_wrap_number(bender_native_registry_count());
t[6]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_CONTINUATIONS));
t[7]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_CONTINUATION_REFUSALS));
t[8]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_NATIVE_RETURNS));
t[9]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_INTERP_CALLS));
t[10]=bender_wrap_number(bender_native_stat(BENDER_NATIVE_STAT_REGISTRY_OVERFLOWS));
return bender_wrap_tuple(bender_tuple_end(t)); }
static Bender cfun_executor_exit_stat(int32_t argc, Bender *argv) {
bender_fixarity(argc,1); int32_t op=bender_getinteger(argv,0);
return bender_wrap_number(bender_native_exit_stat(op)); }
/* int32-domain bitwise helpers: boxed Bender errors outside int32
 * (integral doubles accepted); results wrap int32; shift counts mask
 * to 5 bits. Callers range/integrality-check operands (fail loud). */
static int32_t k_band32(int32_t a, int32_t b) { return a & b; }
static int32_t k_bor32(int32_t a, int32_t b) { return a | b; }
static int32_t k_bxor32(int32_t a, int32_t b) { return a ^ b; }
static int32_t k_sl32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a << ((uint32_t)b & 31u)); }
static int32_t k_sr32(int32_t a, int32_t b) { uint32_t n = (uint32_t)b & 31u; int32_t r = (int32_t)((uint32_t)a >> n); if ((a < 0) && (n != 0)) { r |= (int32_t)(~0u << (32u - n)); } return r; }
static int32_t k_sru32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a >> ((uint32_t)b & 31u)); }


/* AI-authored (S1-b) inline bodies, after the linked wrappers they may call. */
/* AI-authored (S4b) pure C function calls from executors (tools/native-spec-cfun.ben). */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((unused))
#endif
static int nx_s4_pure_cfun(BenderCFunction cf, int32_t argc, const Bender *argv) {
    int32_t n;
    if (0 == (n = bender_native_pure_math_cfun(cf))) return 0;
    if (argc != n) return 0;
    for (int32_t i = 0; i < argc; i++) if (!bender_checktype(argv[i], BENDER_NUMBER)) return 0;
    return 1;
}
/* Embedded by callgraph.ben into generated native.c. Keep the report free
 * of Bender allocations and object traversal: it is an exit-time snapshot. */
#if BENDER_NATIVE_TELEMETRY
typedef struct {
    int id;
    const char *name;
    uint64_t entries, ops, exits, chains;
} BenderWorkRow;
static const char *bender_work_path;
void native_work_profile_path(const char *path) { bender_work_path = path; }

static void bender_work_json_string(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '\\' || c == '"') { fputc('\\', f); fputc(c, f); }
        else if (c < 32) fprintf(f, "\\u%04x", (unsigned)c);
        else fputc(c, f);
    }
    fputc('"', f);
}

static void bender_work_report(void) {
    if (!bender_work_path) return;
    FILE *f = strcmp(bender_work_path, "-") ? fopen(bender_work_path, "w") : stderr;
    if (!f) { fprintf(stderr, "work-profile: cannot open %s\n", bender_work_path); return; }
    BenderWorkRow rows[] = {
        {1,"branch-weighted",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},
{2,"branch-extra",nx_2_entries,nx_2_ops,nx_2_vmexits,nx_2_conts},
{3,"branch-copy",nx_3_entries,nx_3_ops,nx_3_vmexits,nx_3_conts},
{4,"branch-root",nx_4_entries,nx_4_ops,nx_4_vmexits,nx_4_conts},

        {0, NULL, 0, 0, 0, 0}
    };
    size_t n = sizeof(rows) / sizeof(rows[0]) - 1;
    uint64_t ops = 0, entries = 0, exits = 0, chains = 0;
    for (size_t i = 0; i < n; i++) {
        ops += rows[i].ops; entries += rows[i].entries;
        exits += rows[i].exits; chains += rows[i].chains;
    }
    fprintf(f, "{\n  \"schema\":1,\n  \"deterministic\":{\n");
#define WORK_FIELD(key, val, tail) fprintf(f, "    \"" key "\":%" PRIu64 tail, (uint64_t)(val))
    WORK_FIELD("interpreted_dispatches", bender_native_stat(BENDER_NATIVE_STAT_INTERP_DISPATCHES), ",\n");
    WORK_FIELD("interpreted_calls", bender_native_stat(BENDER_NATIVE_STAT_INTERP_CALLS), ",\n");
    WORK_FIELD("chained_calls", bender_native_stat(BENDER_NATIVE_STAT_CONTINUATIONS), ",\n");
    WORK_FIELD("native_ops", ops, ",\n");
    WORK_FIELD("native_entries", entries, ",\n");
    WORK_FIELD("vm_exits", bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS), ",\n");
    WORK_FIELD("native_boundary_exits", exits, ",\n");
    WORK_FIELD("continuation_refusals", bender_native_stat(BENDER_NATIVE_STAT_CONTINUATION_REFUSALS), "\n  },\n");
    fprintf(f, "  \"advisory_gc\":{\n");
    WORK_FIELD("allocations", bender_native_stat(BENDER_NATIVE_STAT_ALLOCATIONS), ",\n");
    WORK_FIELD("requested_bytes", bender_native_stat(BENDER_NATIVE_STAT_ALLOC_BYTES), ",\n");
    WORK_FIELD("barrier_calls", bender_native_stat(BENDER_NATIVE_STAT_BARRIER_CALLS), ",\n");
    WORK_FIELD("major_cycles", bender_native_stat(BENDER_NATIVE_STAT_GC_MAJOR), ",\n");
    WORK_FIELD("minor_cycles", bender_native_stat(BENDER_NATIVE_STAT_GC_MINOR), ",\n");
    WORK_FIELD("fiber_minor_cycles", bender_native_stat(BENDER_NATIVE_STAT_GC_FIBER_MINOR), ",\n");
    WORK_FIELD("process_minor_cycles", bender_native_stat(BENDER_NATIVE_STAT_GC_PROCESS_MINOR), "\n  },\n");
#undef WORK_FIELD
    for (int field = 0; field < 2; field++) {
        fprintf(f, field ? "  \"top_vm_exits\":[" : "  \"top_native_ops\":[");
        unsigned char picked[sizeof(rows) / sizeof(rows[0])];
        memset(picked, 0, sizeof(picked));
        size_t printed = 0;
        for (size_t k = 0; k < n && k < 10; k++) {
            size_t best = n;
            uint64_t score = 0;
            for (size_t i = 0; i < n; i++) {
                uint64_t v = field ? rows[i].exits : rows[i].ops;
                if (!picked[i] && v && (best == n || v > score ||
                        (v == score && rows[i].id < rows[best].id))) {
                    best = i; score = v;
                }
            }
            if (best == n) break;
            picked[best] = 1;
            fprintf(f, "%s\n    {\"id\":%d,\"name\":", printed++ ? "," : "", rows[best].id);
            bender_work_json_string(f, rows[best].name);
            fprintf(f, ",\"entries\":%" PRIu64 ",\"ops\":%" PRIu64
                    ",\"vm_exits\":%" PRIu64 ",\"chained_calls\":%" PRIu64 "}",
                    rows[best].entries, rows[best].ops, rows[best].exits, rows[best].chains);
        }
        fprintf(f, "\n  ]%s\n", field ? "" : ",");
    }
    fprintf(f, "}\n");
    if (f != stderr) fclose(f);
    fprintf(stderr, "work-profile: interpreted=%" PRIu64 " native-ops=%" PRIu64
            " vm-exits=%" PRIu64 " chained=%" PRIu64 " (%s)\n",
            bender_native_stat(BENDER_NATIVE_STAT_INTERP_DISPATCHES), ops,
            bender_native_stat(BENDER_NATIVE_STAT_VM_EXITS), chains, bender_work_path);
}
#endif
#if BENDER_NATIVE_TELEMETRY
static void native_telemetry_report_all(void) {
}
#endif

void native_init(BenderTable *env) {
#if BENDER_NATIVE_TELEMETRY
    atexit(native_telemetry_report_all);
    atexit(bender_work_report);
#endif
    static const BenderReg regs[] = {
    { "executor-register", cfun_executor_register, NULL },
    { "executor-stats", cfun_executor_stats, NULL },
    { "executor-global-stats", cfun_executor_global_stats, NULL },
    { "executor-exit-stat", cfun_executor_exit_stat, NULL },
    { NULL, NULL, NULL } };
    bender_cfuns(env, "native", regs);
    bender_native_register_predicates(env);
    bender_native_registry_add(&nx_1_code);
    bender_native_registry_add(&nx_2_code);
    bender_native_registry_add(&nx_3_code);
    bender_native_registry_add(&nx_4_code);
    if (bender_native_registry_count() > 0) {
        fprintf(stderr, "native_init: available 4 frame executors\n");
    } else {
        fprintf(stderr, "native_init: 4 frame executors in this image, but this runtime was built WITHOUT BENDER_NATIVE_EXECUTORS -- the executor tier is inert and every registration will fail\n");
    }
}
Bender native_protected_installer(const char *key) {
 return bender_wrap_nil();
}
