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
#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_1_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_1_entries, nx_1_edges, nx_1_fallbacks, nx_1_ops, nx_1_vmexits, nx_1_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[2];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[2];
#endif
static const uint32_t nx_1_words[] = {16777734,515};
static const BenderNativeConstant nx_1_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {3};
static const BenderNativeCode nx_1_code;
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static double nx_1_raw(double a,double b) { return a + b; }
static BenderNativeStep nx_1_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_1_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_1_ops += nxops_; nx_1_fallbacks += nxfallbacks_; nx_1_vmexits += nxvmexits_; nx_1_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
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
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { if (ctx) bender_native_private_context_init(ctx); NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
NX_ENTRY();
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
default: if (ctx) bender_native_private_context_init(ctx); NX_FLUSH(); return BENDER_NATIVE_VM;
}
L0: {
NX_TICK();
double nxa_, nxb_, nxr_;
if (ctx && bender_native_private_args(ctx,f,pc,&nxa_,&nxb_)) {
#ifdef BENDER_NATIVE_PRIVATE_ARGS_HOOK
BENDER_NATIVE_PRIVATE_ARGS_HOOK(0);
#endif
  nxr_ = nx_1_raw(nxa_,nxb_);
  if (!bender_native_private_result(ctx,f,pc,nxr_)) {
    s = f->data + f->frame; s[2] = bender_wrap_number(nxr_);
    bender_native_private_context_init(ctx);
  }
} else {
  if (ctx) bender_native_private_context_init(ctx);
  NX_NUM(0,0); NX_NUM(1,0);
  nxa_ = bender_unwrap_number(s[0]); nxb_ = bender_unwrap_number(s[1]);
  nxr_ = nx_1_raw(nxa_,nxb_);
  s[2] = bender_wrap_number(nxr_);
}
NX_RETIRE(0);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_1_code,0);
#endif
goto L1;
}
L1:; NX_BOUNDARY(1);
#undef NX_ENTRY
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
#undef NX_RETIRE
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_NUM
}
static BenderNativeStep nx_1(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_1_core(f,d,pc,NULL); }
static BenderNativeStep nx_1_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_1_core(f,d,pc,ctx); }
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,2,3,2,2,2,1625030656,0,1};
static const BenderNativePrivateSpec nx_1_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_1_code,nx_1_private,BENDER_NATIVE_PRIVATE_LEAF,0,0,0,0,1,{0,1},2};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_2_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_2_entries, nx_2_edges, nx_2_fallbacks, nx_2_ops, nx_2_vmexits, nx_2_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_2_retired[2];
static BENDER_THREAD_LOCAL uint8_t nx_2_retired_overflow[2];
#endif
static const uint32_t nx_2_words[] = {16777736,515};
static const BenderNativeConstant nx_2_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_2_mask[] = {3};
static const BenderNativeCode nx_2_code;
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static double nx_2_raw(double a,double b) { return a - b; }
static BenderNativeStep nx_2_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_2_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_2_ops += nxops_; nx_2_fallbacks += nxfallbacks_; nx_2_vmexits += nxvmexits_; nx_2_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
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
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { if (ctx) bender_native_private_context_init(ctx); NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
NX_ENTRY();
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
default: if (ctx) bender_native_private_context_init(ctx); NX_FLUSH(); return BENDER_NATIVE_VM;
}
L0: {
NX_TICK();
double nxa_, nxb_, nxr_;
if (ctx && bender_native_private_args(ctx,f,pc,&nxa_,&nxb_)) {
#ifdef BENDER_NATIVE_PRIVATE_ARGS_HOOK
BENDER_NATIVE_PRIVATE_ARGS_HOOK(0);
#endif
  nxr_ = nx_2_raw(nxa_,nxb_);
  if (!bender_native_private_result(ctx,f,pc,nxr_)) {
    s = f->data + f->frame; s[2] = bender_wrap_number(nxr_);
    bender_native_private_context_init(ctx);
  }
} else {
  if (ctx) bender_native_private_context_init(ctx);
  NX_NUM(0,0); NX_NUM(1,0);
  nxa_ = bender_unwrap_number(s[0]); nxb_ = bender_unwrap_number(s[1]);
  nxr_ = nx_2_raw(nxa_,nxb_);
  s[2] = bender_wrap_number(nxr_);
}
NX_RETIRE(0);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_2_code,0);
#endif
goto L1;
}
L1:; NX_BOUNDARY(1);
#undef NX_ENTRY
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
#undef NX_RETIRE
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_NUM
}
static BenderNativeStep nx_2(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_2_core(f,d,pc,NULL); }
static BenderNativeStep nx_2_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_2_core(f,d,pc,ctx); }
static const BenderNativeCode nx_2_code = {nx_2,nx_2_words,nx_2_constants,nx_2_mask,2,3,2,2,2,1625030656,0,1};
static const BenderNativePrivateSpec nx_2_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_2_code,nx_2_private,BENDER_NATIVE_PRIVATE_LEAF,0,0,0,0,1,{0,1},2};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_3_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_3_entries, nx_3_edges, nx_3_fallbacks, nx_3_ops, nx_3_vmexits, nx_3_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_3_retired[2];
static BENDER_THREAD_LOCAL uint8_t nx_3_retired_overflow[2];
#endif
static const uint32_t nx_3_words[] = {16777738,515};
static const BenderNativeConstant nx_3_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_3_mask[] = {3};
static const BenderNativeCode nx_3_code;
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static double nx_3_raw(double a,double b) { return a * b; }
static BenderNativeStep nx_3_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_3_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_3_ops += nxops_; nx_3_fallbacks += nxfallbacks_; nx_3_vmexits += nxvmexits_; nx_3_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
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
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { if (ctx) bender_native_private_context_init(ctx); NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
NX_ENTRY();
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
default: if (ctx) bender_native_private_context_init(ctx); NX_FLUSH(); return BENDER_NATIVE_VM;
}
L0: {
NX_TICK();
double nxa_, nxb_, nxr_;
if (ctx && bender_native_private_args(ctx,f,pc,&nxa_,&nxb_)) {
#ifdef BENDER_NATIVE_PRIVATE_ARGS_HOOK
BENDER_NATIVE_PRIVATE_ARGS_HOOK(0);
#endif
  nxr_ = nx_3_raw(nxa_,nxb_);
  if (!bender_native_private_result(ctx,f,pc,nxr_)) {
    s = f->data + f->frame; s[2] = bender_wrap_number(nxr_);
    bender_native_private_context_init(ctx);
  }
} else {
  if (ctx) bender_native_private_context_init(ctx);
  NX_NUM(0,0); NX_NUM(1,0);
  nxa_ = bender_unwrap_number(s[0]); nxb_ = bender_unwrap_number(s[1]);
  nxr_ = nx_3_raw(nxa_,nxb_);
  s[2] = bender_wrap_number(nxr_);
}
NX_RETIRE(0);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_3_code,0);
#endif
goto L1;
}
L1:; NX_BOUNDARY(1);
#undef NX_ENTRY
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
#undef NX_RETIRE
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_NUM
}
static BenderNativeStep nx_3(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_3_core(f,d,pc,NULL); }
static BenderNativeStep nx_3_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_3_core(f,d,pc,ctx); }
static const BenderNativeCode nx_3_code = {nx_3,nx_3_words,nx_3_constants,nx_3_mask,2,3,2,2,2,1625030656,0,1};
static const BenderNativePrivateSpec nx_3_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_3_code,nx_3_private,BENDER_NATIVE_PRIVATE_LEAF,0,0,0,0,1,{0,1},2};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_4_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_4_entries, nx_4_edges, nx_4_fallbacks, nx_4_ops, nx_4_vmexits, nx_4_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_4_retired[5];
static BENDER_THREAD_LOCAL uint8_t nx_4_retired_overflow[5];
#endif
static const uint32_t nx_4_words[] = {16843525,131890,1077,33817349,771};
static const BenderNativeConstant nx_4_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_4_mask[] = {31};
static const BenderNativeCode nx_4_code;
static void nx_4_push_committed(void) {
#if BENDER_NATIVE_TELEMETRY
nx_4_ops++;
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
if (nx_4_retired[1] == UINT64_MAX) nx_4_retired_overflow[1] = 1; else nx_4_retired[1]++;
#endif
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_4_code,1);
#endif
}
static BenderNativeStep nx_4_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_4_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_4_ops += nxops_; nx_4_fallbacks += nxfallbacks_; nx_4_vmexits += nxvmexits_; nx_4_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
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
#define NX_EXIT(K,R) do { *pc = d->bytecode + (K); NX_FLUSH(); return (R); } while (0)
#define NX_BOUNDARY(K) do { NX_VMEXIT(); NX_EXIT(K,BENDER_NATIVE_VM); } while (0)
#define NX_NUM(S,K) do { if (!bender_checktype(s[S], BENDER_NUMBER)) { if (ctx) bender_native_private_context_init(ctx); NX_FALLBACK(); NX_EXIT(K,BENDER_NATIVE_VM); } } while (0)
NX_ENTRY();
switch (*pc - d->bytecode) {
case 0: goto L0;
case 1: goto L1;
case 2: goto L2;
case 3: goto L3;
case 4: goto L4;
default: if (ctx) bender_native_private_context_init(ctx); NX_FLUSH(); return BENDER_NATIVE_VM;
}
L0: {
NX_TICK(); NX_NUM(1,0);
double nxprefix_ = bender_unwrap_number(s[1]) + (double)(1);
s[3] = bender_wrap_number(nxprefix_);
NX_RETIRE(0);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_4_code,0);
#endif
*pc = d->bytecode + 1;
if (ctx) {
  if (bender_checktype(s[2],BENDER_NUMBER)) {
    if (bender_native_private_prepare(ctx,f,pc,nxprefix_,bender_unwrap_number(s[2]))) {
#ifdef BENDER_NATIVE_PRIVATE_PREPARE_HOOK
BENDER_NATIVE_PRIVATE_PREPARE_HOOK(1);
#endif
    }
  } else bender_native_private_context_init(ctx);
}
goto L1;
}
L1:;
*pc = d->bytecode + 1;
if (ctx) {
  NX_FLUSH();
  if (bender_native_private_push2(ctx,f,pc,nx_4_push_committed)) {
    s = f->data + f->frame;
    BenderStackFrame *nxframe_ = (BenderStackFrame *)(s - BENDER_FRAME_SIZE);
    if (!nxframe_->func || !nxframe_->func->def) {
      bender_native_private_context_init(ctx); NX_VMEXIT(); NX_FLUSH(); return BENDER_NATIVE_VM;
    }
    d = nxframe_->func->def;
    if (!bender_native_matches(d,&nx_4_code) || *pc != d->bytecode + 2) {
      bender_native_private_context_init(ctx); NX_VMEXIT(); NX_FLUSH(); return BENDER_NATIVE_VM;
    }
    goto L2;
  }
  bender_native_private_context_init(ctx);
}
NX_BOUNDARY(1);
L2: {
NX_TICK();
*pc = d->bytecode + 2;
if (ctx) {
  NX_FLUSH(); int nxcall_ = bender_native_private_call(ctx,f,pc);
  if (nxcall_ == 1) { NX_CONT();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_4_code,2);
#endif
    NX_FLUSH(); return BENDER_NATIVE_FRAME; }
  if (nxcall_ == 2) { NX_EXIT(2,BENDER_NATIVE_INTERRUPT); }
  bender_native_private_context_init(ctx); s = f->data + f->frame;
}
if (f->stack_overflowed) { NX_EXIT(2,BENDER_NATIVE_VM); }
uint32_t *nxnext_ = NULL;
int nxcall_ = bender_native_call_enter(f,s[0],f->stacktop - f->stackstart,d->bytecode + 2,&nxnext_);
if (nxcall_ == 1) { NX_CONT();
NX_RETIRE(2);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_4_code,2);
#endif
  *pc = nxnext_; NX_FLUSH(); return BENDER_NATIVE_FRAME; }
if (nxcall_ == 2) { NX_EXIT(2,BENDER_NATIVE_INTERRUPT); }
NX_BOUNDARY(2);
}
L3: {
NX_TICK(); double nxinput_, nxpost_;
*pc = d->bytecode + 3;
if (ctx && bender_native_private_take(ctx,f,pc,&nxinput_)) {
#ifdef BENDER_NATIVE_PRIVATE_TAKE_HOOK
BENDER_NATIVE_PRIVATE_TAKE_HOOK(3);
#endif
} else {
  if (ctx) bender_native_private_context_init(ctx);
  NX_NUM(4,3); nxinput_ = bender_unwrap_number(s[4]);
}
nxpost_ = nxinput_ + (double)(2);
s[3] = bender_wrap_number(nxpost_);
NX_RETIRE(3);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_4_code,3);
#endif
goto L4;
}
L4:; NX_BOUNDARY(4);
#undef NX_ENTRY
#undef NX_TICK
#undef NX_FALLBACK
#undef NX_VMEXIT
#undef NX_CONT
#undef NX_FLUSH
#undef NX_RETIRE
#undef NX_EXIT
#undef NX_BOUNDARY
#undef NX_NUM
}
static BenderNativeStep nx_4(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_4_core(f,d,pc,NULL); }
static BenderNativeStep nx_4_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_4_core(f,d,pc,ctx); }
static const BenderNativeCode nx_4_code = {nx_4,nx_4_words,nx_4_constants,nx_4_mask,5,5,3,3,3,1625030656,0,1};
static const BenderNativePrivateSpec nx_4_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_4_code,nx_4_private,BENDER_NATIVE_PRIVATE_CALLER,0,1,2,3,4,{3,2},4};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static void nx_private_register_all(void) {
  (void)bender_native_private_register(&nx_1_private_spec);
  (void)bender_native_private_register(&nx_2_private_spec);
  (void)bender_native_private_register(&nx_3_private_spec);
  (void)bender_native_private_register(&nx_4_private_spec);
}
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
        {1,"private-bench-add",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},
{2,"private-bench-sub",nx_2_entries,nx_2_ops,nx_2_vmexits,nx_2_conts},
{3,"private-bench-mul",nx_3_entries,nx_3_ops,nx_3_vmexits,nx_3_conts},
{4,"private-bench-caller",nx_4_entries,nx_4_ops,nx_4_vmexits,nx_4_conts},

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
    nx_private_register_all();
    if (bender_native_registry_count() > 0) {
        fprintf(stderr, "native_init: available 4 frame executors\n");
    } else {
        fprintf(stderr, "native_init: 4 frame executors in this image, but this runtime was built WITHOUT BENDER_NATIVE_EXECUTORS -- the executor tier is inert and every registration will fail\n");
    }
}
Bender native_protected_installer(const char *key) {
 return bender_wrap_nil();
}
