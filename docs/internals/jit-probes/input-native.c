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
static Bender cfun_executor_register(int32_t argc, Bender *argv) {
bender_fixarity(argc,2); BenderFunction *f = bender_getfunction(argv,1);
int ok = 0; switch (bender_getinteger(argv,0)) {
case 1: ok = bender_native_register(f, &nx_1_code); break;
default: break; } if (!ok) fprintf(stderr, "native executor registration refused id=%d\n", (int) bender_getinteger(argv,0));
return bender_wrap_boolean(ok); }
static Bender cfun_executor_stats(int32_t argc, Bender *argv) {
bender_fixarity(argc,1); uint64_t a=0,b=0,c=0,d=0,e=0,g=0; switch(bender_getinteger(argv,0)) {
case 1: a=nx_1_entries; b=nx_1_edges; c=nx_1_fallbacks; d=nx_1_ops; e=nx_1_vmexits; g=nx_1_conts; break;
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
        {1,"mandel-iter",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},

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
    if (bender_native_registry_count() > 0) {
        fprintf(stderr, "native_init: available 1 frame executors\n");
    } else {
        fprintf(stderr, "native_init: 1 frame executors in this image, but this runtime was built WITHOUT BENDER_NATIVE_EXECUTORS -- the executor tier is inert and every registration will fail\n");
    }
}
Bender native_protected_installer(const char *key) {
 return bender_wrap_nil();
}
