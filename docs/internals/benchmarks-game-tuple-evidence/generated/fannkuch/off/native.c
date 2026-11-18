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
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[27];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[27];
#endif
static const uint32_t nx_1_words[] = {575,811,33752099,328734,50398548,84082748,16974597,4294966044,811,1107,263755,984606,1323,263963,117770275,526366,83888468,117443156,168099900,151453756,17106181,17237767,4294965276,16974597,1107,4294963484,771};
static const BenderNativeConstant nx_1_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {0x0000000000fc3fe3};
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
default: return BENDER_NATIVE_VM; }
L0:;
{ Bender nxlen_receiver_ = s[0]; int32_t nxlen_;
switch (bender_type(nxlen_receiver_)) {
case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD:
  nxlen_ = bender_string_length(bender_unwrap_string(nxlen_receiver_)); break;
case BENDER_ARRAY: nxlen_ = bender_unwrap_array(nxlen_receiver_)->count; break;
case BENDER_BUFFER: nxlen_ = bender_unwrap_buffer(nxlen_receiver_)->count; break;
case BENDER_TUPLE: nxlen_ = bender_tuple_length(bender_unwrap_tuple(nxlen_receiver_)); break;
case BENDER_STRUCT: nxlen_ = bender_struct_length(bender_unwrap_struct(nxlen_receiver_)); break;
case BENDER_TABLE: nxlen_ = bender_unwrap_table(nxlen_receiver_)->count; break;
default: NX_BOUNDARY(0); }
s[2] = bender_wrap_integer(nxlen_); NX_TICK(); NX_RETIRE(0); }
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
NX_NUM(2,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[2]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L8;
}
L4:;
NX_TICK();
{ Bender nxcallee_ = s[1];
  if (f->stack_overflowed) { NX_EXIT(4, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(4); }
  Bender nxargv_[1]; nxargv_[0] = s[3];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[5] = nxpred_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(4, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      s[5] = nxco_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(4); }
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 4);
      s = f->data + f->frame;
      s[5] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(5, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(4, BENDER_NATIVE_VM);
  } }
L5:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[3]; Bender nxval_ = s[5];
  bender_native_set_pc(f, d->bytecode + 5);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(5);
  } }
L6:;
NX_TICK();
NX_NUM(3,6);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L7:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(7,BENDER_NATIVE_INTERRUPT);
goto L2;
L8:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(8);
L9:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(9, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(9); }
  Bender nxargv_[1]; nxargv_[0] = bender_wrap_integer(0);
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[4] = nxpred_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(9, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      s[4] = nxco_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(9); }
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 9);
      s = f->data + f->frame;
      s[4] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(10, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(9, BENDER_NATIVE_VM);
  } }
L10:;
NX_TICK();
NX_NUM(4,10);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[4]) != (double)(0));
L11:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L26;
}
L12:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(12);
L13:;
NX_TICK();
s[7] = s[4]; NX_RETIRE(13);
L14:;
NX_TICK();
NX_NUM(5,14);
NX_NUM(7,14);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[7]));
L15:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L23;
}
L16:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(16, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(16); }
  Bender nxargv_[1]; nxargv_[0] = s[5];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[9] = nxpred_;
      f->stacktop = f->stackstart;
      goto L17;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(16, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(16, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(16, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L17;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(16, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L17;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(16, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L17;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(16, BENDER_NATIVE_INTERRUPT); }
      s[9] = nxco_;
      f->stacktop = f->stackstart;
      goto L17;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(16); }
      if (bender_native_poll(1)) { NX_EXIT(16, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 16);
      s = f->data + f->frame;
      s[9] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(17, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(16, BENDER_NATIVE_VM);
  } }
L17:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(17, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(17); }
  Bender nxargv_[1]; nxargv_[0] = s[7];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[10] = nxpred_;
      f->stacktop = f->stackstart;
      goto L18;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(17, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(17, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(17, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L18;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(17, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L18;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(17, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L18;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(17, BENDER_NATIVE_INTERRUPT); }
      s[10] = nxco_;
      f->stacktop = f->stackstart;
      goto L18;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(17); }
      if (bender_native_poll(1)) { NX_EXIT(17, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 17);
      s = f->data + f->frame;
      s[10] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(18, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(17, BENDER_NATIVE_VM);
  } }
L18:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[5]; Bender nxval_ = s[10];
  bender_native_set_pc(f, d->bytecode + 18);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(18);
  } }
L19:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[7]; Bender nxval_ = s[9];
  bender_native_set_pc(f, d->bytecode + 19);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(19);
  } }
L20:;
NX_TICK();
NX_NUM(5,20);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L21:;
NX_TICK();
NX_NUM(7,21);
s[7] = bender_wrap_number(bender_unwrap_number(s[7]) - (double)(1));
L22:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(22,BENDER_NATIVE_INTERRUPT);
goto L14;
L23:;
NX_TICK();
NX_NUM(3,23);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L24:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(24, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(24); }
  Bender nxargv_[1]; nxargv_[0] = bender_wrap_integer(0);
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[4] = nxpred_;
      f->stacktop = f->stackstart;
      goto L25;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(24, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(24, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(24, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L25;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(24, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L25;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(24, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L25;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(24, BENDER_NATIVE_INTERRUPT); }
      s[4] = nxco_;
      f->stacktop = f->stackstart;
      goto L25;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(24); }
      if (bender_native_poll(1)) { NX_EXIT(24, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 24);
      s = f->data + f->frame;
      s[4] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(25, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(24, BENDER_NATIVE_VM);
  } }
L25:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(25,BENDER_NATIVE_INTERRUPT);
goto L10;
L26:;
NX_BOUNDARY(26);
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
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,27,11,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_2_retired[60];
static BENDER_THREAD_LOCAL uint8_t nx_2_retired_overflow[60];
#endif
static const uint32_t nx_2_words[] = {1323,50660899,263710,84213820,17106181,4294966300,1323,67115,1835,198683,2345,3148062,17304139,330270,17304327,134938940,722971,4294966044,562,2861,723509,84544289,133918,656667,168168202,185009926,2858,3116,185339220,1838366,1771806,50859301,331038,328766,2857,2346,4294965020,3155,3627,135139107,397086,17698821,268439892,286130236,1052187,4294965788,201850940,134287188,17764359,268960060,134287188,987170,200734,2857,4294960412,17303557,4294959900,4278584841,4294955292,1795};
static const BenderNativeConstant nx_2_constants[] = {
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{BENDER_NIL,0}};
static const uint64_t nx_2_mask[] = {0x01f818ffe3e3ffff};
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
const int nxs3_ = bender_native_s3lite;
#ifndef NX_SAME_BITS
#if defined(BENDER_NANBOX_64) || defined(BENDER_NANBOX_32)
#define NX_SAME_BITS(A, B) ((A).u64 == (B).u64)
#else
#define NX_SAME_BITS(A, B) ((A).type == (B).type && (A).as.u64 == (B).as.u64)
#endif
#endif
#ifndef NX_FIELD_SLOW
#define NX_FIELD_SLOW bender_native_table_field_slow
#endif
(void) nxs3_;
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
case 41: goto L41;
case 42: goto L42;
case 43: goto L43;
case 44: goto L44;
case 45: goto L45;
case 46: goto L46;
case 47: goto L47;
case 48: goto L48;
case 49: goto L49;
case 50: goto L50;
case 51: goto L51;
case 52: goto L52;
case 53: goto L53;
case 54: goto L54;
case 55: goto L55;
case 56: goto L56;
case 57: goto L57;
case 58: goto L58;
case 59: goto L59;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
NX_NUM(5,1);
NX_NUM(3,1);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[3]));
L2:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L6;
}
L3:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[5]; Bender nxval_ = s[5];
  bender_native_set_pc(f, d->bytecode + 3);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(3);
  } }
L4:;
NX_TICK();
NX_NUM(5,4);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L5:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(5,BENDER_NATIVE_INTERRUPT);
goto L1;
L6:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(6);
L7:;
NX_TICK();
s[6] = bender_wrap_integer(1); NX_RETIRE(7);
L8:;
NX_TICK();
s[7] = bender_wrap_integer(0); NX_RETIRE(8);
L9:;
NX_TICK();
s[8] = s[3]; NX_RETIRE(9);
L10:;
NX_TICK();
s[9] = bender_wrap_true(); NX_RETIRE(10);
L11:;
NX_TICK();
if (!bender_truthy(s[9])) {
goto L59;
}
L12:;
NX_TICK();
NX_NUM(8,12);
s[10] = bender_wrap_boolean(bender_unwrap_number(s[8]) != (double)(1));
L13:;
NX_TICK();
if (!bender_truthy(s[10])) {
goto L18;
}
L14:;
NX_TICK();
NX_NUM(8,14);
s[11] = bender_wrap_number(bender_unwrap_number(s[8]) - (double)(1));
L15:;
NX_TICK();
{ Bender nxds_ = s[1]; Bender nxkey_ = s[11]; Bender nxval_ = s[8];
  bender_native_set_pc(f, d->bytecode + 15);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(15);
  } }
L16:;
NX_TICK();
s[8] = s[11]; NX_RETIRE(16);
L17:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(17,BENDER_NATIVE_INTERRUPT);
goto L12;
L18:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(18); }
f->data[f->stacktop++] = s[2];
f->data[f->stacktop++] = s[0];
L19:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(19); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 0 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(19); }
s[11] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 0] : nxenv_->as.values[0];
NX_TICK(); NX_RETIRE(19); }
L20:;
NX_TICK();
{ Bender nxcallee_ = s[11];
  if (f->stack_overflowed) { NX_EXIT(20, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[10] = nxpred_;
      f->stacktop = f->stackstart;
      goto L21;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(20, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(20, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(20, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L21;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(20, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L21;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(20, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, f->data + f->stackstart);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L21;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(20, BENDER_NATIVE_INTERRUPT); }
      s[10] = nxco_;
      f->stacktop = f->stackstart;
      goto L21;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(20, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 20);
      s = f->data + f->frame;
      s[10] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(21, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(20, BENDER_NATIVE_VM);
  } }
L21:;
NX_TICK();
NX_NUM(10,21);
NX_NUM(5,21);
s[11] = bender_wrap_boolean(bender_unwrap_number(s[10]) > bender_unwrap_number(s[5]));
L22:;
NX_TICK();
if (!bender_truthy(s[11])) {
goto L24;
}
L23:;
NX_TICK();
s[5] = s[10]; NX_RETIRE(23);
L24:;
NX_TICK();
NX_NUM(6,24);
NX_NUM(10,24);
s[11] = bender_wrap_number(bender_unwrap_number(s[6]) * bender_unwrap_number(s[10]));
L25:;
NX_TICK();
NX_NUM(7,25);
NX_NUM(11,25);
s[7] = bender_wrap_number(bender_unwrap_number(s[7]) + bender_unwrap_number(s[11]));
L26:;
NX_TICK();
s[11] = bender_wrap_false(); NX_RETIRE(26);
L27:;
NX_TICK();
s[12] = d->constants[0]; NX_RETIRE(27);
L28:;
NX_TICK();
{ Bender nxcallee_ = s[12];
  if (f->stack_overflowed) { NX_EXIT(28, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(28); }
  Bender nxargv_[1]; nxargv_[0] = s[11];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[13] = nxpred_;
      f->stacktop = f->stackstart;
      goto L29;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(28, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(28, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(28, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[13] = nxret_;
      f->stacktop = f->stackstart;
      goto L29;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(28, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[13] = nxret_;
      f->stacktop = f->stackstart;
      goto L29;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(28, BENDER_NATIVE_INTERRUPT); }
      s[13] = nxco_;
      f->stacktop = f->stackstart;
      goto L29;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(28); }
      if (bender_native_poll(1)) { NX_EXIT(28, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 28);
      s = f->data + f->frame;
      s[13] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(29, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(28, BENDER_NATIVE_VM);
  } }
L29:;
NX_TICK();
if (!bender_truthy(s[13])) {
goto L57;
}
L30:;
NX_TICK();
if (!bender_truthy(s[9])) {
goto L57;
}
L31:;
NX_TICK();
if (bender_checktype(s[8], BENDER_NUMBER) && bender_checktype(s[3], BENDER_NUMBER)) {
  s[13] = bender_wrap_boolean(bender_unwrap_number(s[8]) == bender_unwrap_number(s[3]));
} else {
  BenderType nxta_ = bender_type(s[8]);
  BenderType nxtb_ = bender_type(s[3]);
  if (nxta_ == nxtb_ && (nxta_ == BENDER_STRING || nxta_ == BENDER_SYMBOL ||
      nxta_ == BENDER_KEYWORD || nxta_ == BENDER_NIL || nxta_ == BENDER_BOOLEAN ||
      nxta_ == BENDER_CFUNCTION || nxta_ == BENDER_FUNCTION)) {
    s[13] = bender_wrap_boolean(bender_equals(s[8], s[3]));
  } else if ((nxs3_ & 2) && (nxta_ != nxtb_ || nxta_ == BENDER_TABLE ||
      nxta_ == BENDER_ARRAY || nxta_ == BENDER_BUFFER || nxta_ == BENDER_FIBER ||
      nxta_ == BENDER_POINTER)) {
    s[13] = bender_wrap_boolean((nxta_ == nxtb_ && bender_equals(s[8], s[3])));
  } else { NX_BOUNDARY(31); }
}
L32:;
NX_TICK();
if (!bender_truthy(s[13])) {
goto L37;
}
L33:;
NX_TICK();
{ Bender nxds_ = s[4]; Bender nxkey_ = bender_wrap_integer(0); Bender nxval_ = s[5];
  bender_native_set_pc(f, d->bytecode + 33);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(33);
  } }
L34:;
NX_TICK();
s[11] = bender_wrap_true(); NX_RETIRE(34);
L35:;
NX_TICK();
s[9] = bender_wrap_false(); NX_RETIRE(35);
L36:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(36,BENDER_NATIVE_INTERRUPT);
goto L27;
L37:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(37, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(37); }
  Bender nxargv_[1]; nxargv_[0] = bender_wrap_integer(0);
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[12] = nxpred_;
      f->stacktop = f->stackstart;
      goto L38;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(37, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(37, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(37, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[12] = nxret_;
      f->stacktop = f->stackstart;
      goto L38;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(37, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[12] = nxret_;
      f->stacktop = f->stackstart;
      goto L38;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(37, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[12] = nxret_;
      f->stacktop = f->stackstart;
      goto L38;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(37, BENDER_NATIVE_INTERRUPT); }
      s[12] = nxco_;
      f->stacktop = f->stackstart;
      goto L38;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(37); }
      if (bender_native_poll(1)) { NX_EXIT(37, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 37);
      s = f->data + f->frame;
      s[12] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(38, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(37, BENDER_NATIVE_VM);
  } }
L38:;
NX_TICK();
s[14] = bender_wrap_integer(0); NX_RETIRE(38);
L39:;
NX_TICK();
NX_NUM(14,39);
NX_NUM(8,39);
s[15] = bender_wrap_boolean(bender_unwrap_number(s[14]) < bender_unwrap_number(s[8]));
L40:;
NX_TICK();
if (!bender_truthy(s[15])) {
goto L46;
}
L41:;
NX_TICK();
NX_NUM(14,41);
s[16] = bender_wrap_number(bender_unwrap_number(s[14]) + (double)(1));
L42:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(42, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(42); }
  Bender nxargv_[1]; nxargv_[0] = s[16];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[17] = nxpred_;
      f->stacktop = f->stackstart;
      goto L43;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(42, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(42, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(42, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[17] = nxret_;
      f->stacktop = f->stackstart;
      goto L43;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(42, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[17] = nxret_;
      f->stacktop = f->stackstart;
      goto L43;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(42, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[17] = nxret_;
      f->stacktop = f->stackstart;
      goto L43;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(42, BENDER_NATIVE_INTERRUPT); }
      s[17] = nxco_;
      f->stacktop = f->stackstart;
      goto L43;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(42); }
      if (bender_native_poll(1)) { NX_EXIT(42, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 42);
      s = f->data + f->frame;
      s[17] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(43, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(42, BENDER_NATIVE_VM);
  } }
L43:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[14]; Bender nxval_ = s[17];
  bender_native_set_pc(f, d->bytecode + 43);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(43);
  } }
L44:;
NX_TICK();
s[14] = s[16]; NX_RETIRE(44);
L45:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(45,BENDER_NATIVE_INTERRUPT);
goto L39;
L46:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[8]; Bender nxval_ = s[12];
  bender_native_set_pc(f, d->bytecode + 46);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(46);
  } }
L47:;
NX_TICK();
{ Bender nxcallee_ = s[1];
  if (f->stack_overflowed) { NX_EXIT(47, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(47); }
  Bender nxargv_[1]; nxargv_[0] = s[8];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[15] = nxpred_;
      f->stacktop = f->stackstart;
      goto L48;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(47, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[15] = nxret_;
      f->stacktop = f->stackstart;
      goto L48;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[15] = nxret_;
      f->stacktop = f->stackstart;
      goto L48;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[15] = nxret_;
      f->stacktop = f->stackstart;
      goto L48;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
      s[15] = nxco_;
      f->stacktop = f->stackstart;
      goto L48;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(47); }
      if (bender_native_poll(1)) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 47);
      s = f->data + f->frame;
      s[15] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(48, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(47, BENDER_NATIVE_VM);
  } }
L48:;
NX_TICK();
NX_NUM(15,48);
s[16] = bender_wrap_number(bender_unwrap_number(s[15]) - (double)(1));
L49:;
NX_TICK();
{ Bender nxds_ = s[1]; Bender nxkey_ = s[8]; Bender nxval_ = s[16];
  bender_native_set_pc(f, d->bytecode + 49);
  if (!NX_ARRAY_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_BUFFER_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE) &&
      !NX_TABLE_PUT(nxds_, nxkey_, nxval_ NX_COMMIT_NONE)) {
    NX_BOUNDARY(49);
  } }
L50:;
NX_TICK();
{ Bender nxcallee_ = s[1];
  if (f->stack_overflowed) { NX_EXIT(50, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(50); }
  Bender nxargv_[1]; nxargv_[0] = s[8];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[15] = nxpred_;
      f->stacktop = f->stackstart;
      goto L51;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(50, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(50, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(50, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[15] = nxret_;
      f->stacktop = f->stackstart;
      goto L51;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(50, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[15] = nxret_;
      f->stacktop = f->stackstart;
      goto L51;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(50, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[15] = nxret_;
      f->stacktop = f->stackstart;
      goto L51;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(50, BENDER_NATIVE_INTERRUPT); }
      s[15] = nxco_;
      f->stacktop = f->stackstart;
      goto L51;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(50); }
      if (bender_native_poll(1)) { NX_EXIT(50, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 50);
      s = f->data + f->frame;
      s[15] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(51, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(50, BENDER_NATIVE_VM);
  } }
L51:;
NX_TICK();
NX_NUM(15,51);
s[16] = bender_wrap_boolean(bender_unwrap_number(s[15]) > (double)(0));
L52:;
NX_TICK();
if (!bender_truthy(s[16])) {
goto L55;
}
L53:;
NX_TICK();
s[11] = bender_wrap_true(); NX_RETIRE(53);
L54:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(54,BENDER_NATIVE_INTERRUPT);
goto L27;
L55:;
NX_TICK();
NX_NUM(8,55);
s[8] = bender_wrap_number(bender_unwrap_number(s[8]) + (double)(1));
L56:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(56,BENDER_NATIVE_INTERRUPT);
goto L27;
L57:;
NX_TICK();
NX_NUM(6,57);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) * (double)(-1));
L58:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(58,BENDER_NATIVE_INTERRUPT);
goto L11;
L59:;
NX_BOUNDARY(59);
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
static const BenderNativeCode nx_2_code = {nx_2,nx_2_words,nx_2_constants,nx_2_mask,60,18,5,5,5,1625030656,1,1};
static Bender cfun_executor_register(int32_t argc, Bender *argv) {
bender_fixarity(argc,2); BenderFunction *f = bender_getfunction(argv,1);
int ok = 0; switch (bender_getinteger(argv,0)) {
case 1: ok = bender_native_register(f, &nx_1_code); break;
case 2: ok = bender_native_register(f, &nx_2_code); break;
default: break; } if (!ok) fprintf(stderr, "native executor registration refused id=%d\n", (int) bender_getinteger(argv,0));
return bender_wrap_boolean(ok); }
static Bender cfun_executor_stats(int32_t argc, Bender *argv) {
bender_fixarity(argc,1); uint64_t a=0,b=0,c=0,d=0,e=0,g=0; switch(bender_getinteger(argv,0)) {
case 1: a=nx_1_entries; b=nx_1_edges; c=nx_1_fallbacks; d=nx_1_ops; e=nx_1_vmexits; g=nx_1_conts; break;
case 2: a=nx_2_entries; b=nx_2_edges; c=nx_2_fallbacks; d=nx_2_ops; e=nx_2_vmexits; g=nx_2_conts; break;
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
        {1,"count-flips",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},
{2,"fannkuch-core",nx_2_entries,nx_2_ops,nx_2_vmexits,nx_2_conts},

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
    if (bender_native_registry_count() > 0) {
        fprintf(stderr, "native_init: available 2 frame executors\n");
    } else {
        fprintf(stderr, "native_init: 2 frame executors in this image, but this runtime was built WITHOUT BENDER_NATIVE_EXECUTORS -- the executor tier is inert and every registration will fail\n");
    }
}
Bender native_protected_installer(const char *key) {
 return bender_wrap_nil();
}
