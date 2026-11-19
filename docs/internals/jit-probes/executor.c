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
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[23];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[23];
#endif
static const uint32_t nx_1_words[] = {555,811,1067,1325,84149795,1115678,50529546,33687306,33753098,133419,134810122,17433094,117770248,525062,50530314,33688074,168298758,67700770,133150,796,17040389,4294962716,1027};
static const BenderNativeConstant nx_1_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {0x00000000000fffff};
/* AI-authored bounded PC0 split: exact generic resumes retained. */
#include <bender-native-poll.h>
static
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
BenderNativeStep nx_1_resume(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
BenderNativePollView nxpv_ = {0}; if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof nxpv_,&nxpv_)) nxpv_.auto_suspend = NULL;
#define bender_native_poll(C) bender_native_poll_visible(&nxpv_,(C))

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
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(3); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 0 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(3); }
s[5] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 0] : nxenv_->as.values[0];
NX_TICK(); NX_RETIRE(3); }
L4:;
NX_TICK();
NX_NUM(4,4);
NX_NUM(5,4);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[5]));
L5:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L22;
}
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(3,6);
s[5] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[3]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(2,7);
s[7] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[2]));
L8:;
NX_TICK();
NX_NUM(3,8);
NX_NUM(2,8);
s[8] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[2]));
L9:;
NX_TICK();
s[9] = bender_wrap_integer(2); NX_RETIRE(9);
L10:;
NX_TICK();
NX_NUM(9,10);
NX_NUM(8,10);
s[10] = bender_wrap_number(bender_unwrap_number(s[9]) * bender_unwrap_number(s[8]));
L11:;
NX_TICK();
NX_NUM(10,11);
NX_NUM(1,11);
s[2] = bender_wrap_number(bender_unwrap_number(s[10]) + bender_unwrap_number(s[1]));
L12:;
NX_TICK();
NX_NUM(5,12);
NX_NUM(7,12);
s[8] = bender_wrap_number(bender_unwrap_number(s[5]) - bender_unwrap_number(s[7]));
L13:;
NX_TICK();
NX_NUM(8,13);
NX_NUM(0,13);
s[3] = bender_wrap_number(bender_unwrap_number(s[8]) + bender_unwrap_number(s[0]));
L14:;
NX_TICK();
NX_NUM(3,14);
NX_NUM(3,14);
s[8] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[3]));
L15:;
NX_TICK();
NX_NUM(2,15);
NX_NUM(2,15);
s[10] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[2]));
L16:;
NX_TICK();
NX_NUM(8,16);
NX_NUM(10,16);
s[9] = bender_wrap_number(bender_unwrap_number(s[8]) + bender_unwrap_number(s[10]));
L17:;
NX_TICK();
NX_NUM(9,17);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[9]) > (double)(4));
L18:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L20;
}
L19:;
NX_TICK();
goto L22;
L20:;
NX_TICK();
NX_NUM(4,20);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L21:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(21,BENDER_NATIVE_INTERRUPT);
goto L3;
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

#undef bender_native_poll

#include <fenv.h>
#include <float.h>
static
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
BenderNativeStep nx_1_pc0(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
BenderNativePollView nxpv_ = {0}; if (!bender_native_poll_view(BENDER_NATIVE_POLL_VIEW_VERSION,sizeof nxpv_,&nxpv_)) nxpv_.auto_suspend = NULL;
#define bender_native_poll(C) bender_native_poll_visible(&nxpv_,(C))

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
#ifdef BENDER_NATIVE_PC0_HOOK
BENDER_NATIVE_PC0_HOOK();
#endif
goto L0;
L0:;
#if FLT_EVAL_METHOD == 0 && !defined(__FAST_MATH__)
{ volatile double nx_min_ = 0x1p-1022, nx_half_ = nx_min_ * 0.5, nx_sub_ = 0x1p-1074, nx_one_ = 1.0, nx_sub_keep_ = nx_sub_ * nx_one_;
if (fegetround() != FE_TONEAREST || !(nx_half_ > 0.0) || !(nx_sub_keep_ > 0.0)) goto nxrg_generic0_;
Bender nxrg_[11]; memcpy(nxrg_,s,sizeof nxrg_);
double nxrv_2 = 0.0;
double nxrv_3 = 0.0;
double nxrv_4 = 0.0;
goto R0;
R0:;
/* BENDER_REGION_GUARD 0:0 */
if (!bender_checktype(nxrg_[0],BENDER_NUMBER) || !(bender_unwrap_number(nxrg_[0]) >= -0x1p+200 && bender_unwrap_number(nxrg_[0]) <= 0x1p+200)) {
memcpy(s,nxrg_,sizeof nxrg_);
goto nxrg_generic0_;
}
/* BENDER_REGION_GUARD 0:1 */
if (!bender_checktype(nxrg_[1],BENDER_NUMBER) || !(bender_unwrap_number(nxrg_[1]) >= -0x1p+200 && bender_unwrap_number(nxrg_[1]) <= 0x1p+200)) {
memcpy(s,nxrg_,sizeof nxrg_);
goto nxrg_generic0_;
}
NX_TICK();
nxrv_2 = 0x0p+0;
nxrg_[2] = bender_wrap_number(nxrv_2);
NX_RETIRE(0);
R1:;
NX_TICK();
nxrv_3 = 0x0p+0;
nxrg_[3] = bender_wrap_number(nxrv_3);
NX_RETIRE(1);
R2:;
NX_TICK();
nxrv_4 = 0x0p+0;
nxrg_[4] = bender_wrap_number(nxrv_4);
NX_RETIRE(2);
R3:;
memcpy(s,nxrg_,sizeof nxrg_);
{ BenderFunction *fn_ = ((BenderStackFrame *)(s-BENDER_FRAME_SIZE))->func;
if (!fn_ || fn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(3); }
BenderFuncEnv *env_ = fn_->envs[0];
if (!env_ || env_->length <= 0 || !bender_env_valid(env_)) { NX_BOUNDARY(3); }
nxrg_[5] = env_->offset > 0 ? env_->as.fiber->data[env_->offset+0] : env_->as.values[0];
NX_TICK(); NX_RETIRE(3); }
R4:;
/* BENDER_REGION_GUARD 4:5 */
if (!bender_checktype(nxrg_[5],BENDER_NUMBER) || !(bender_unwrap_number(nxrg_[5]) >= 0x0p+0 && bender_unwrap_number(nxrg_[5]) <= 0x1.fffffffcp+30)) {
memcpy(s,nxrg_,sizeof nxrg_);
goto L4;
}
#ifdef BENDER_NATIVE_MANDEL_HOOK
BENDER_NATIVE_MANDEL_HOOK();
#endif
NX_TICK(); { double left_ = nxrv_4; double right_ = bender_unwrap_number(nxrg_[5]);
nxrg_[6] = bender_wrap_boolean(left_ < right_); }
R5:;
NX_TICK(); { Bender source_ = nxrg_[6];
if (!bender_truthy(source_)) {
goto R22; } }
R6:;
NX_TICK(); { double left_ = nxrv_3; double right_ = nxrv_3;
nxrg_[5] = bender_wrap_number(left_ * right_);
}
R7:;
NX_TICK(); { double left_ = nxrv_2; double right_ = nxrv_2;
nxrg_[7] = bender_wrap_number(left_ * right_);
}
R8:;
NX_TICK(); { double left_ = nxrv_3; double right_ = nxrv_2;
nxrg_[8] = bender_wrap_number(left_ * right_);
}
R9:;
NX_TICK();
nxrg_[9] = bender_wrap_number(0x1p+1);
NX_RETIRE(9);
R10:;
NX_TICK(); { double left_ = bender_unwrap_number(nxrg_[9]); double right_ = bender_unwrap_number(nxrg_[8]);
nxrg_[10] = bender_wrap_number(left_ * right_);
}
R11:;
NX_TICK(); { double left_ = bender_unwrap_number(nxrg_[10]); double right_ = bender_unwrap_number(nxrg_[1]);
nxrv_2 = left_ + right_;
nxrg_[2] = bender_wrap_number(nxrv_2);
}
R12:;
NX_TICK(); { double left_ = bender_unwrap_number(nxrg_[5]); double right_ = bender_unwrap_number(nxrg_[7]);
nxrg_[8] = bender_wrap_number(left_ - right_);
}
R13:;
NX_TICK(); { double left_ = bender_unwrap_number(nxrg_[8]); double right_ = bender_unwrap_number(nxrg_[0]);
nxrv_3 = left_ + right_;
nxrg_[3] = bender_wrap_number(nxrv_3);
}
R14:;
NX_TICK(); { double left_ = nxrv_3; double right_ = nxrv_3;
nxrg_[8] = bender_wrap_number(left_ * right_);
}
R15:;
NX_TICK(); { double left_ = nxrv_2; double right_ = nxrv_2;
nxrg_[10] = bender_wrap_number(left_ * right_);
}
R16:;
NX_TICK(); { double left_ = bender_unwrap_number(nxrg_[8]); double right_ = bender_unwrap_number(nxrg_[10]);
nxrg_[9] = bender_wrap_number(left_ + right_);
}
R17:;
NX_TICK(); { double left_ = bender_unwrap_number(nxrg_[9]); double right_ = 0x1p+2;
nxrg_[8] = bender_wrap_boolean(left_ > right_); }
R18:;
NX_TICK(); { Bender source_ = nxrg_[8];
if (!bender_truthy(source_)) {
goto R20; } }
R19:;
NX_TICK();
goto R22;
R20:;
NX_TICK(); { double left_ = nxrv_4; double right_ = 0x1p+0;
nxrv_4 = left_ + right_;
nxrg_[4] = bender_wrap_number(nxrv_4);
}
R21:;
NX_TICK();
memcpy(s,nxrg_,sizeof nxrg_);
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(21,BENDER_NATIVE_INTERRUPT);
goto R3;
R22:;
memcpy(s,nxrg_,sizeof nxrg_);
NX_BOUNDARY(22);
}
#endif
nxrg_generic0_:;
nxrg_old0_:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(3); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 0 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(3); }
s[5] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 0] : nxenv_->as.values[0];
NX_TICK(); NX_RETIRE(3); }
L4:;
NX_TICK();
NX_NUM(4,4);
NX_NUM(5,4);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[5]));
L5:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L22;
}
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(3,6);
s[5] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[3]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(2,7);
s[7] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[2]));
L8:;
NX_TICK();
NX_NUM(3,8);
NX_NUM(2,8);
s[8] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[2]));
L9:;
NX_TICK();
s[9] = bender_wrap_integer(2); NX_RETIRE(9);
L10:;
NX_TICK();
NX_NUM(9,10);
NX_NUM(8,10);
s[10] = bender_wrap_number(bender_unwrap_number(s[9]) * bender_unwrap_number(s[8]));
L11:;
NX_TICK();
NX_NUM(10,11);
NX_NUM(1,11);
s[2] = bender_wrap_number(bender_unwrap_number(s[10]) + bender_unwrap_number(s[1]));
L12:;
NX_TICK();
NX_NUM(5,12);
NX_NUM(7,12);
s[8] = bender_wrap_number(bender_unwrap_number(s[5]) - bender_unwrap_number(s[7]));
L13:;
NX_TICK();
NX_NUM(8,13);
NX_NUM(0,13);
s[3] = bender_wrap_number(bender_unwrap_number(s[8]) + bender_unwrap_number(s[0]));
L14:;
NX_TICK();
NX_NUM(3,14);
NX_NUM(3,14);
s[8] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[3]));
L15:;
NX_TICK();
NX_NUM(2,15);
NX_NUM(2,15);
s[10] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[2]));
L16:;
NX_TICK();
NX_NUM(8,16);
NX_NUM(10,16);
s[9] = bender_wrap_number(bender_unwrap_number(s[8]) + bender_unwrap_number(s[10]));
L17:;
NX_TICK();
NX_NUM(9,17);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[9]) > (double)(4));
L18:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L20;
}
L19:;
NX_TICK();
goto L22;
L20:;
NX_TICK();
NX_NUM(4,20);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L21:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(21,BENDER_NATIVE_INTERRUPT);
goto L3;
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

#undef bender_native_poll

static BenderNativeStep nx_1(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
if (*pc == d->bytecode) return nx_1_pc0(f,d,pc);
#ifdef BENDER_NATIVE_RESUME_HOOK
BENDER_NATIVE_RESUME_HOOK();
#endif
return nx_1_resume(f,d,pc);
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,23,11,2,2,2,1625030656,0,1};

const BenderNativeCode *jit_probe_descriptor(void) { return &nx_1_code; }
