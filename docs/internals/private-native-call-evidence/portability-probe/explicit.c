#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_600_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_600_entries, nx_600_edges, nx_600_fallbacks, nx_600_ops, nx_600_vmexits, nx_600_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_600_retired[2];
static BENDER_THREAD_LOCAL uint8_t nx_600_retired_overflow[2];
#endif
static const uint32_t nx_600_words[] = {16777734,515};
static const BenderNativeConstant nx_600_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_600_mask[] = {3};
static const BenderNativeCode nx_600_code;
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static double nx_600_raw(double a,double b) { return a + b; }
static BenderNativeStep nx_600_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_600_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_600_ops += nxops_; nx_600_fallbacks += nxfallbacks_; nx_600_vmexits += nxvmexits_; nx_600_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_600_retired[K] == UINT64_MAX) nx_600_retired_overflow[K] = 1; else nx_600_retired[K]++; } while (0)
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
  nxr_ = nx_600_raw(nxa_,nxb_);
  if (!bender_native_private_result(ctx,f,pc,nxr_)) {
    s = f->data + f->frame; s[2] = bender_wrap_number(nxr_);
    bender_native_private_context_init(ctx);
  }
} else {
  if (ctx) bender_native_private_context_init(ctx);
  NX_NUM(0,0); NX_NUM(1,0);
  nxa_ = bender_unwrap_number(s[0]); nxb_ = bender_unwrap_number(s[1]);
  nxr_ = nx_600_raw(nxa_,nxb_);
  s[2] = bender_wrap_number(nxr_);
}
NX_RETIRE(0);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_600_code,0);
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
static BenderNativeStep nx_600(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_600_core(f,d,pc,NULL); }
static BenderNativeStep nx_600_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_600_core(f,d,pc,ctx); }
static const BenderNativeCode nx_600_code = {nx_600,nx_600_words,nx_600_constants,nx_600_mask,2,3,2,2,2,1625030656,0,1};
static const BenderNativePrivateSpec nx_600_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_600_code,nx_600_private,BENDER_NATIVE_PRIVATE_LEAF,0,0,0,0,1,{0,1},2};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_601_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_601_entries, nx_601_edges, nx_601_fallbacks, nx_601_ops, nx_601_vmexits, nx_601_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_601_retired[2];
static BENDER_THREAD_LOCAL uint8_t nx_601_retired_overflow[2];
#endif
static const uint32_t nx_601_words[] = {16777736,515};
static const BenderNativeConstant nx_601_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_601_mask[] = {3};
static const BenderNativeCode nx_601_code;
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static double nx_601_raw(double a,double b) { return a - b; }
static BenderNativeStep nx_601_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_601_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_601_ops += nxops_; nx_601_fallbacks += nxfallbacks_; nx_601_vmexits += nxvmexits_; nx_601_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_601_retired[K] == UINT64_MAX) nx_601_retired_overflow[K] = 1; else nx_601_retired[K]++; } while (0)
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
  nxr_ = nx_601_raw(nxa_,nxb_);
  if (!bender_native_private_result(ctx,f,pc,nxr_)) {
    s = f->data + f->frame; s[2] = bender_wrap_number(nxr_);
    bender_native_private_context_init(ctx);
  }
} else {
  if (ctx) bender_native_private_context_init(ctx);
  NX_NUM(0,0); NX_NUM(1,0);
  nxa_ = bender_unwrap_number(s[0]); nxb_ = bender_unwrap_number(s[1]);
  nxr_ = nx_601_raw(nxa_,nxb_);
  s[2] = bender_wrap_number(nxr_);
}
NX_RETIRE(0);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_601_code,0);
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
static BenderNativeStep nx_601(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_601_core(f,d,pc,NULL); }
static BenderNativeStep nx_601_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_601_core(f,d,pc,ctx); }
static const BenderNativeCode nx_601_code = {nx_601,nx_601_words,nx_601_constants,nx_601_mask,2,3,2,2,2,1625030656,0,1};
static const BenderNativePrivateSpec nx_601_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_601_code,nx_601_private,BENDER_NATIVE_PRIVATE_LEAF,0,0,0,0,1,{0,1},2};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_602_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_602_entries, nx_602_edges, nx_602_fallbacks, nx_602_ops, nx_602_vmexits, nx_602_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_602_retired[2];
static BENDER_THREAD_LOCAL uint8_t nx_602_retired_overflow[2];
#endif
static const uint32_t nx_602_words[] = {16777738,515};
static const BenderNativeConstant nx_602_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_602_mask[] = {3};
static const BenderNativeCode nx_602_code;
#if defined(__GNUC__) || defined(__clang__)
__attribute__((noinline))
#endif
static double nx_602_raw(double a,double b) { return a * b; }
static BenderNativeStep nx_602_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_602_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_602_ops += nxops_; nx_602_fallbacks += nxfallbacks_; nx_602_vmexits += nxvmexits_; nx_602_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_602_retired[K] == UINT64_MAX) nx_602_retired_overflow[K] = 1; else nx_602_retired[K]++; } while (0)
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
  nxr_ = nx_602_raw(nxa_,nxb_);
  if (!bender_native_private_result(ctx,f,pc,nxr_)) {
    s = f->data + f->frame; s[2] = bender_wrap_number(nxr_);
    bender_native_private_context_init(ctx);
  }
} else {
  if (ctx) bender_native_private_context_init(ctx);
  NX_NUM(0,0); NX_NUM(1,0);
  nxa_ = bender_unwrap_number(s[0]); nxb_ = bender_unwrap_number(s[1]);
  nxr_ = nx_602_raw(nxa_,nxb_);
  s[2] = bender_wrap_number(nxr_);
}
NX_RETIRE(0);
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_602_code,0);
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
static BenderNativeStep nx_602(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_602_core(f,d,pc,NULL); }
static BenderNativeStep nx_602_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_602_core(f,d,pc,ctx); }
static const BenderNativeCode nx_602_code = {nx_602,nx_602_words,nx_602_constants,nx_602_mask,2,3,2,2,2,1625030656,0,1};
static const BenderNativePrivateSpec nx_602_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_602_code,nx_602_private,BENDER_NATIVE_PRIVATE_LEAF,0,0,0,0,1,{0,1},2};
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif

#include <bender-native-private.h>
#include <math.h>
#include <float.h>
#if FLT_EVAL_METHOD != 0 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error Native private ABI requires binary64 double evaluation
#endif
typedef char nx_603_binary64_size[(sizeof(double) == sizeof(uint64_t)) ? 1 : -1];
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_603_entries, nx_603_edges, nx_603_fallbacks, nx_603_ops, nx_603_vmexits, nx_603_conts;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_603_retired[5];
static BENDER_THREAD_LOCAL uint8_t nx_603_retired_overflow[5];
#endif
static const uint32_t nx_603_words[] = {16843525,131890,1077,33817349,771};
static const BenderNativeConstant nx_603_constants[] = {{BENDER_NIL,0}};
static const uint64_t nx_603_mask[] = {31};
static const BenderNativeCode nx_603_code;
static void nx_603_push_committed(void) {
#if BENDER_NATIVE_TELEMETRY
nx_603_ops++;
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
if (nx_603_retired[1] == UINT64_MAX) nx_603_retired_overflow[1] = 1; else nx_603_retired[1]++;
#endif
#ifdef BENDER_NATIVE_PRIVATE_RETIRE_HOOK
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_603_code,1);
#endif
}
static BenderNativeStep nx_603_core(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) {
#if defined(BENDER_NATIVE_PRIVATE_CALLS) && !BENDER_NATIVE_PRIVATE_CALLS
if (ctx) bender_native_private_context_init(ctx); ctx = NULL;
#endif
Bender *s = f->data + f->frame;
#if BENDER_NATIVE_TELEMETRY
uint64_t nxops_ = 0, nxfallbacks_ = 0, nxvmexits_ = 0, nxconts_ = 0;
#define NX_ENTRY() (nx_603_entries++)
#define NX_TICK() (nxops_++)
#define NX_FALLBACK() (nxfallbacks_++)
#define NX_VMEXIT() (nxvmexits_++)
#define NX_CONT() (nxconts_++)
#define NX_FLUSH() do { nx_603_ops += nxops_; nx_603_fallbacks += nxfallbacks_; nx_603_vmexits += nxvmexits_; nx_603_conts += nxconts_; nxops_ = nxfallbacks_ = nxvmexits_ = nxconts_ = 0; } while (0)
#else
#define NX_ENTRY() ((void)0)
#define NX_TICK() ((void)0)
#define NX_FALLBACK() ((void)0)
#define NX_VMEXIT() ((void)0)
#define NX_CONT() ((void)0)
#define NX_FLUSH() ((void)0)
#endif
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
#define NX_RETIRE(K) do { if (nx_603_retired[K] == UINT64_MAX) nx_603_retired_overflow[K] = 1; else nx_603_retired[K]++; } while (0)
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_603_code,0);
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
  if (bender_native_private_push2(ctx,f,pc,nx_603_push_committed)) {
    s = f->data + f->frame;
    BenderStackFrame *nxframe_ = (BenderStackFrame *)(s - BENDER_FRAME_SIZE);
    if (!nxframe_->func || !nxframe_->func->def) {
      bender_native_private_context_init(ctx); NX_VMEXIT(); NX_FLUSH(); return BENDER_NATIVE_VM;
    }
    d = nxframe_->func->def;
    if (!bender_native_matches(d,&nx_603_code) || *pc != d->bytecode + 2) {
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_603_code,2);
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_603_code,2);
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
BENDER_NATIVE_PRIVATE_RETIRE_HOOK(&nx_603_code,3);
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
static BenderNativeStep nx_603(BenderFiber *f,BenderFuncDef *d,uint32_t **pc) { return nx_603_core(f,d,pc,NULL); }
static BenderNativeStep nx_603_private(BenderFiber *f,BenderFuncDef *d,uint32_t **pc,BenderNativePrivateContext *ctx) { return nx_603_core(f,d,pc,ctx); }
static const BenderNativeCode nx_603_code = {nx_603,nx_603_words,nx_603_constants,nx_603_mask,5,5,3,3,3,1625030656,0,1};
static const BenderNativePrivateSpec nx_603_private_spec = {BENDER_NATIVE_PRIVATE_ABI_VERSION,sizeof(BenderNativePrivateSpec),&nx_603_code,nx_603_private,BENDER_NATIVE_PRIVATE_CALLER,0,1,2,3,4,{3,2},4};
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
static BENDER_THREAD_LOCAL uint64_t nx_604_entries, nx_604_edges, nx_604_fallbacks, nx_604_ops, nx_604_vmexits, nx_604_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_604_retired[10];
static BENDER_THREAD_LOCAL uint8_t nx_604_retired_overflow[10];
#endif
static const uint32_t nx_604_words[] = {1323,1579,67438371,395038,50463027,2101,134612486,17106181,4294965788,1539};
static const BenderNativeConstant nx_604_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_604_mask[] = {0x00000000000003ff};
static BenderNativeStep nx_604(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_604_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_604_edges += nxl_edges_; nx_604_fallbacks += nxl_fallbacks_; nx_604_ops += nxl_ops_; nx_604_vmexits += nxl_vmexits_; nx_604_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_604_retired[K] == UINT64_MAX) nx_604_retired_overflow[K] = 1; else nx_604_retired[K]++; } while (0)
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
goto L9;
}
L4:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(4); }
f->data[f->stacktop++] = s[1];
f->data[f->stacktop++] = s[2];
f->data[f->stacktop++] = s[3];
L5:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(5, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[8] = nxpred_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(5, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, f->data + f->stackstart);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      s[8] = nxco_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 5);
      s = f->data + f->frame;
      s[8] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(6, BENDER_NATIVE_VM);
  } else {
      uint32_t *nxnpc_ = NULL;
      int nxcont_ = bender_native_call_enter(f, nxcallee_, nxargc_,
                                            d->bytecode + 5, &nxnpc_);
      if (nxcont_ == 1) { NX_CONT(); *pc = nxnpc_; NX_FLUSH(); return BENDER_NATIVE_FRAME; }
      if (nxcont_ == 2) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      NX_EXIT(5, BENDER_NATIVE_VM);
  } }
L6:;
NX_TICK();
NX_NUM(6,6);
NX_NUM(8,6);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) + bender_unwrap_number(s[8]));
L7:;
NX_TICK();
NX_NUM(5,7);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L8:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(8,BENDER_NATIVE_INTERRUPT);
goto L2;
L9:;
NX_BOUNDARY(9);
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
static const BenderNativeCode nx_604_code = {nx_604,nx_604_words,nx_604_constants,nx_604_mask,10,9,5,5,5,1625030656,0,1};

