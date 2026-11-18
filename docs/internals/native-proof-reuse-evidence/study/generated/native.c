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
static const uint32_t nx_2_words[] = {16777738,515};
static const BenderNativeConstant nx_2_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_2_mask[] = {3};
static const BenderNativeCode nx_2_code;
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static double nx_2_raw(double a,double b) { return a * b; }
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
static BENDER_THREAD_LOCAL uint64_t nx_3_retired[5];
static BENDER_THREAD_LOCAL uint8_t nx_3_retired_overflow[5];
#endif
static const uint32_t nx_3_words[] = {16843525,131890,1077,33817349,771};
static const BenderNativeConstant nx_3_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_3_mask[] = {31};
static const BenderNativeCode nx_3_code;
static void nx_3_push_committed(void) {
#if BENDER_NATIVE_TELEMETRY
nx_3_ops++;
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
if (nx_3_retired[1] == UINT64_MAX) nx_3_retired_overflow[1] = 1; else nx_3_retired[1]++;
#endif
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_3_code,1);
#endif
}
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_3_code,0);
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
  if (bender_native_private_push2(ctx,f,pc,nx_3_push_committed)) {
    s = f->data + f->frame;
    BenderStackFrame *nxframe_ = (BenderStackFrame *)(s - BENDER_FRAME_SIZE);
    if (!nxframe_->func || !nxframe_->func->def) {
      bender_native_private_context_init(ctx); NX_VMEXIT(); NX_FLUSH(); return BENDER_NATIVE_VM;
    }
    d = nxframe_->func->def;
    if (!bender_native_matches(d,&nx_3_code) || *pc != d->bytecode + 2) {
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_3_code,2);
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_3_code,2);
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_3_code,3);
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
static BenderNativeStep nx_3(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_3_core(f,d,pc,NULL); }
static BenderNativeStep nx_3_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_3_core(f,d,pc,ctx); }
static const BenderNativeCode nx_3_code = {nx_3,nx_3_words,nx_3_constants,nx_3_mask,5,5,3,3,3,1625030656,0,1};
static const BenderNativePrivateSpec nx_3_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_3_code,nx_3_private,BENDER_NATIVE_PRIVATE_CALLER,0,1,2,3,4,{3,2},4};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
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
static BENDER_THREAD_LOCAL uint64_t nx_4_retired[12];
static BENDER_THREAD_LOCAL uint8_t nx_4_retired_overflow[12];
#endif
static const uint32_t nx_4_words[] = {1323,1579,67438371,526110,84019206,50856243,2357,84478470,168166918,17106181,4294965276,1539};
static const BenderNativeConstant nx_4_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_4_mask[] = {0x0000000000000fff};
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[6] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(5,2);
NX_NUM(4,2);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[4]));
L3:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L11;
}
L4:;
NX_TICK();
NX_NUM(2,4);
NX_NUM(5,4);
s[8] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[5]));
L5:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(5); }
f->data[f->stacktop++] = s[1];
f->data[f->stacktop++] = s[8];
f->data[f->stacktop++] = s[3];
L6:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(6, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[9] = nxpred_;
      f->stacktop = f->stackstart;
      goto L7;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(6, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L7;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      s[9] = nxco_;
      f->stacktop = f->stackstart;
      goto L7;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 6);
      s = f->data + f->frame;
      s[9] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(7, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(6, BENDER_NATIVE_VM);
  } }
L7:;
NX_TICK();
NX_NUM(9,7);
NX_NUM(5,7);
s[10] = bender_wrap_number(bender_unwrap_number(s[9]) + bender_unwrap_number(s[5]));
L8:;
NX_TICK();
NX_NUM(6,8);
NX_NUM(10,8);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) + bender_unwrap_number(s[10]));
L9:;
NX_TICK();
NX_NUM(5,9);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L10:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(10,BENDER_NATIVE_INTERRUPT);
goto L2;
L11:;
NX_BOUNDARY(11);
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
static const BenderNativeCode nx_4_code = {nx_4,nx_4_words,nx_4_constants,nx_4_mask,12,11,5,5,5,1625030656,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_5_entries, nx_5_edges, nx_5_fallbacks, nx_5_ops, nx_5_vmexits, nx_5_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_5_retired[41];
static BENDER_THREAD_LOCAL uint8_t nx_5_retired_overflow[41];
#endif
static const uint32_t nx_5_words[] = {1579,1835,2091,2347,84281891,2296350,2860,184749066,68908,218696458,185339142,135072774,67895603,2869,67702308,331294,3884,252383238,1051675,1052,69420,252383240,1051675,4140,269225482,68026931,4149,68161060,200222,67628,540,2092,219155974,235341574,17369349,134811174,134686,2347,17171973,4294958364,1795};
static const BenderNativeConstant nx_5_constants[] = {
{BENDER_NUMBER,0.50000000000000000},
{BENDER_NUMBER,0.25000000000000000},
{BENDER_NIL,0}};
static const uint64_t nx_5_mask[] = {0x0000003ff8ffc7ff};
static BenderNativeStep nx_5(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_5_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_5_edges += nxl_edges_; nx_5_fallbacks += nxl_fallbacks_; nx_5_ops += nxl_ops_; nx_5_vmexits += nxl_vmexits_; nx_5_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_5_retired[K] == UINT64_MAX) nx_5_retired_overflow[K] = 1; else nx_5_retired[K]++; } while (0)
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
case 23: goto L23;
case 24: goto L24;
case 25: goto L25;
case 26: goto L26;
case 27: goto L27;
case 28: goto L28;
case 29: goto L29;
case 30: goto L30;
case 31: goto L31;
case 32: goto L32;
case 33: goto L33;
case 34: goto L34;
case 35: goto L35;
case 36: goto L36;
case 37: goto L37;
case 38: goto L38;
case 39: goto L39;
case 40: goto L40;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[6] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[7] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[8] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
s[9] = bender_wrap_integer(0); NX_RETIRE(3);
L4:;
NX_TICK();
NX_NUM(6,4);
NX_NUM(5,4);
s[10] = bender_wrap_boolean(bender_unwrap_number(s[6]) < bender_unwrap_number(s[5]));
L5:;
NX_TICK();
if (!bender_truthy(s[10])) {
goto L40;
}
L6:;
NX_TICK();
s[11] = d->constants[0]; NX_RETIRE(6);
L7:;
NX_TICK();
NX_NUM(3,7);
NX_NUM(11,7);
s[12] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[11]));
L8:;
NX_TICK();
s[13] = d->constants[1]; NX_RETIRE(8);
L9:;
NX_TICK();
NX_NUM(9,9);
NX_NUM(13,9);
s[11] = bender_wrap_number(bender_unwrap_number(s[9]) * bender_unwrap_number(s[13]));
L10:;
NX_TICK();
NX_NUM(12,10);
NX_NUM(11,10);
s[13] = bender_wrap_number(bender_unwrap_number(s[12]) + bender_unwrap_number(s[11]));
L11:;
NX_TICK();
NX_NUM(13,11);
NX_NUM(8,11);
s[12] = bender_wrap_number(bender_unwrap_number(s[13]) + bender_unwrap_number(s[8]));
L12:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(12); }
f->data[f->stacktop++] = s[1];
f->data[f->stacktop++] = s[12];
f->data[f->stacktop++] = s[4];
L13:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(13, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[11] = nxpred_;
      f->stacktop = f->stackstart;
      goto L14;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(13, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[11] = nxret_;
      f->stacktop = f->stackstart;
      goto L14;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
      s[11] = nxco_;
      f->stacktop = f->stackstart;
      goto L14;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 13);
      s = f->data + f->frame;
      s[11] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(14, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(13, BENDER_NATIVE_VM);
  } }
L14:;
NX_TICK();
NX_NUM(9,14);
s[14] = bender_wrap_boolean(bender_unwrap_number(s[9]) < (double)(4));
L15:;
NX_TICK();
if (!bender_truthy(s[14])) {
goto L20;
}
L16:;
NX_TICK();
s[15] = d->constants[0]; NX_RETIRE(16);
L17:;
NX_TICK();
NX_NUM(11,17);
NX_NUM(15,17);
s[16] = bender_wrap_number(bender_unwrap_number(s[11]) + bender_unwrap_number(s[15]));
L18:;
NX_TICK();
s[12] = s[16]; NX_RETIRE(18);
L19:;
NX_TICK();
goto L23;
L20:;
NX_TICK();
s[15] = d->constants[1]; NX_RETIRE(20);
L21:;
NX_TICK();
NX_NUM(11,21);
NX_NUM(15,21);
s[16] = bender_wrap_number(bender_unwrap_number(s[11]) - bender_unwrap_number(s[15]));
L22:;
NX_TICK();
s[12] = s[16]; NX_RETIRE(22);
L23:;
NX_TICK();
s[16] = d->constants[0]; NX_RETIRE(23);
L24:;
NX_TICK();
NX_NUM(12,24);
NX_NUM(16,24);
s[14] = bender_wrap_number(bender_unwrap_number(s[12]) * bender_unwrap_number(s[16]));
L25:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(25); }
f->data[f->stacktop++] = s[2];
f->data[f->stacktop++] = s[14];
f->data[f->stacktop++] = s[4];
L26:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(26, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[16] = nxpred_;
      f->stacktop = f->stackstart;
      goto L27;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(26, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(26, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(26, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[16] = nxret_;
      f->stacktop = f->stackstart;
      goto L27;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(26, BENDER_NATIVE_INTERRUPT); }
      s[16] = nxco_;
      f->stacktop = f->stackstart;
      goto L27;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(26, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 26);
      s = f->data + f->frame;
      s[16] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(27, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(26, BENDER_NATIVE_VM);
  } }
L27:;
NX_TICK();
NX_NUM(16,27);
s[14] = bender_wrap_boolean(bender_unwrap_number(s[16]) < (double)(4));
L28:;
NX_TICK();
if (!bender_truthy(s[14])) {
goto L31;
}
L29:;
NX_TICK();
s[8] = d->constants[1]; NX_RETIRE(29);
L30:;
NX_TICK();
goto L32;
L31:;
NX_TICK();
s[8] = d->constants[0]; NX_RETIRE(31);
L32:;
NX_TICK();
NX_NUM(16,32);
NX_NUM(13,32);
s[14] = bender_wrap_number(bender_unwrap_number(s[16]) + bender_unwrap_number(s[13]));
L33:;
NX_TICK();
NX_NUM(7,33);
NX_NUM(14,33);
s[7] = bender_wrap_number(bender_unwrap_number(s[7]) + bender_unwrap_number(s[14]));
L34:;
NX_TICK();
NX_NUM(9,34);
s[9] = bender_wrap_number(bender_unwrap_number(s[9]) + (double)(1));
L35:;
NX_TICK();
NX_NUM(9,35);
s[14] = bender_wrap_boolean(bender_unwrap_number(s[9]) == (double)(8));
L36:;
NX_TICK();
if (!bender_truthy(s[14])) {
goto L38;
}
L37:;
NX_TICK();
s[9] = bender_wrap_integer(0); NX_RETIRE(37);
L38:;
NX_TICK();
NX_NUM(6,38);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) + (double)(1));
L39:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(39,BENDER_NATIVE_INTERRUPT);
goto L4;
L40:;
NX_BOUNDARY(40);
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
static const BenderNativeCode nx_5_code = {nx_5,nx_5_words,nx_5_constants,nx_5_mask,41,17,6,6,6,1625030656,2,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_6_entries, nx_6_edges, nx_6_fallbacks, nx_6_ops, nx_6_vmexits, nx_6_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_6_retired[14];
static BENDER_THREAD_LOCAL uint8_t nx_6_retired_overflow[14];
#endif
static const uint32_t nx_6_words[] = {1067,1323,50595363,656926,67176198,17238021,133170,2357,34146309,67635718,168101126,17040389,4294964764,1283};
static const BenderNativeConstant nx_6_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_6_mask[] = {0x0000000000003fff};
static BenderNativeStep nx_6(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_6_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_6_edges += nxl_edges_; nx_6_fallbacks += nxl_fallbacks_; nx_6_ops += nxl_ops_; nx_6_vmexits += nxl_vmexits_; nx_6_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_6_retired[K] == UINT64_MAX) nx_6_retired_overflow[K] = 1; else nx_6_retired[K]++; } while (0)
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
s[4] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(4,2);
NX_NUM(3,2);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[3]));
L3:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L13;
}
L4:;
NX_TICK();
NX_NUM(1,4);
NX_NUM(4,4);
s[7] = bender_wrap_number(bender_unwrap_number(s[1]) + bender_unwrap_number(s[4]));
L5:;
NX_TICK();
NX_NUM(7,5);
s[8] = bender_wrap_number(bender_unwrap_number(s[7]) + (double)(1));
L6:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(6); }
f->data[f->stacktop++] = s[8];
f->data[f->stacktop++] = s[2];
L7:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(7, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[9] = nxpred_;
      f->stacktop = f->stackstart;
      goto L8;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(7, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(7, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(7, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L8;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(7, BENDER_NATIVE_INTERRUPT); }
      s[9] = nxco_;
      f->stacktop = f->stackstart;
      goto L8;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(7, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 7);
      s = f->data + f->frame;
      s[9] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(8, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(7, BENDER_NATIVE_VM);
  } }
L8:;
NX_TICK();
NX_NUM(9,8);
s[8] = bender_wrap_number(bender_unwrap_number(s[9]) + (double)(2));
L9:;
NX_TICK();
NX_NUM(8,9);
NX_NUM(4,9);
s[10] = bender_wrap_number(bender_unwrap_number(s[8]) + bender_unwrap_number(s[4]));
L10:;
NX_TICK();
NX_NUM(5,10);
NX_NUM(10,10);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + bender_unwrap_number(s[10]));
L11:;
NX_TICK();
NX_NUM(4,11);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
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
static const BenderNativeCode nx_6_code = {nx_6,nx_6_words,nx_6_constants,nx_6_mask,14,11,4,4,4,1625030656,0,1};
static void nx_private_register_all(void) {
  (void)bender_native_private_register(&nx_1_private_spec);
  (void)bender_native_private_register(&nx_2_private_spec);
  (void)bender_native_private_register(&nx_3_private_spec);
}
static Bender cfun_executor_register(int32_t argc, Bender *argv) {
bender_fixarity(argc,2); BenderFunction *f = bender_getfunction(argv,1);
int ok = 0; switch (bender_getinteger(argv,0)) {
case 1: ok = bender_native_register(f, &nx_1_code); break;
case 2: ok = bender_native_register(f, &nx_2_code); break;
case 3: ok = bender_native_register(f, &nx_3_code); break;
case 4: ok = bender_native_register(f, &nx_4_code); break;
case 5: ok = bender_native_register(f, &nx_5_code); break;
case 6: ok = bender_native_register(f, &nx_6_code); break;
default: break; } if (!ok) fprintf(stderr, "native executor registration refused id=%d\n", (int) bender_getinteger(argv,0));
return bender_wrap_boolean(ok); }
static Bender cfun_executor_stats(int32_t argc, Bender *argv) {
bender_fixarity(argc,1); uint64_t a=0,b=0,c=0,d=0,e=0,g=0; switch(bender_getinteger(argv,0)) {
case 1: a=nx_1_entries; b=nx_1_edges; c=nx_1_fallbacks; d=nx_1_ops; e=nx_1_vmexits; g=nx_1_conts; break;
case 2: a=nx_2_entries; b=nx_2_edges; c=nx_2_fallbacks; d=nx_2_ops; e=nx_2_vmexits; g=nx_2_conts; break;
case 3: a=nx_3_entries; b=nx_3_edges; c=nx_3_fallbacks; d=nx_3_ops; e=nx_3_vmexits; g=nx_3_conts; break;
case 4: a=nx_4_entries; b=nx_4_edges; c=nx_4_fallbacks; d=nx_4_ops; e=nx_4_vmexits; g=nx_4_conts; break;
case 5: a=nx_5_entries; b=nx_5_edges; c=nx_5_fallbacks; d=nx_5_ops; e=nx_5_vmexits; g=nx_5_conts; break;
case 6: a=nx_6_entries; b=nx_6_edges; c=nx_6_fallbacks; d=nx_6_ops; e=nx_6_vmexits; g=nx_6_conts; break;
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
        {1,"residual-add",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},
{2,"residual-mul",nx_2_entries,nx_2_ops,nx_2_vmexits,nx_2_conts},
{3,"residual-edge",nx_3_entries,nx_3_ops,nx_3_vmexits,nx_3_conts},
{4,"residual-light",nx_4_entries,nx_4_ops,nx_4_vmexits,nx_4_conts},
{5,"residual-rich",nx_5_entries,nx_5_ops,nx_5_vmexits,nx_5_conts},
{6,"residual-direct",nx_6_entries,nx_6_ops,nx_6_vmexits,nx_6_conts},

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
    bender_native_registry_add(&nx_5_code);
    bender_native_registry_add(&nx_6_code);
    nx_private_register_all();
    if (bender_native_registry_count() > 0) {
        fprintf(stderr, "native_init: available 6 frame executors\n");
    } else {
        fprintf(stderr, "native_init: 6 frame executors in this image, but this runtime was built WITHOUT BENDER_NATIVE_EXECUTORS -- the executor tier is inert and every registration will fail\n");
    }
}
Bender native_protected_installer(const char *key) {
 return bender_wrap_nil();
}
