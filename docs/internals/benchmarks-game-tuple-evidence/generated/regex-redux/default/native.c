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
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[19];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[19];
#endif
static const uint32_t nx_1_words[] = {552,33620809,1049375,50397754,132179,16909651,1330,1580,395061,460095,67372,84345907,132652,395061,197932,117769300,50398025,4294963484,4};
static const BenderNativeConstant nx_1_constants[] = {
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {0x000000000000063f};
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_nil(); NX_RETIRE(0);
L1:;
NX_TICK();
{ Bender nds_ = s[1]; Bender nkey_ = s[2];
  int32_t nxi_ = -1;
  if (bender_checktype(nkey_, BENDER_NIL)) nxi_ = 0;
  else if (bender_checkint(nkey_)) {
    int32_t nxn_ = bender_unwrap_integer(nkey_);
    nxi_ = (nxn_ == INT32_MAX) ? -1 : nxn_ + 1;
  }
  else { NX_BOUNDARY(1); }
  int32_t nxl_ = -1;
  if (bender_checktype(nds_, BENDER_ARRAY)) nxl_ = bender_unwrap_array(nds_)->count;
  else if (bender_checktype(nds_, BENDER_TUPLE)) nxl_ = bender_tuple_length(bender_unwrap_tuple(nds_));
  else if (bender_checktype(nds_, BENDER_STRING)) nxl_ = bender_string_length(bender_unwrap_string(nds_));
  else if (bender_checktype(nds_, BENDER_BUFFER)) nxl_ = bender_unwrap_buffer(nds_)->count;
  else { NX_BOUNDARY(1); }
  s[3] = ((nxi_ >= 0 && nxi_ < nxl_) ? bender_wrap_integer(nxi_) : bender_wrap_nil()); }
L2:;
NX_TICK();
if (bender_checktype(s[3], BENDER_NIL)) {
goto L18;
}
L3:;
NX_TICK();
{ Bender nxds_ = s[1];
if (!bender_checktype(s[3], BENDER_NUMBER)) { NX_BOUNDARY(3); }
double nxk_ = bender_unwrap_number(s[3]); int32_t nxi_ = (int32_t) nxk_;
if (nxk_ != (double) nxi_ || nxi_ < 0) { NX_BOUNDARY(3); }
if (bender_checktype(nxds_, BENDER_ARRAY)) {
  BenderArray *nxa_ = bender_unwrap_array(nxds_);
  if (nxi_ >= nxa_->count) { NX_BOUNDARY(3); }
  s[2] = nxa_->data[nxi_];
} else if (bender_checktype(nxds_, BENDER_TUPLE)) {
  const Bender *nxt_ = bender_unwrap_tuple(nxds_);
  if (nxi_ >= bender_tuple_length(nxt_)) { NX_BOUNDARY(3); }
  s[2] = nxt_[nxi_];
} else { NX_BOUNDARY(3); } }
L4:;
NX_TICK();
{ Bender nxcallee_ = s[2];
  if (f->stack_overflowed) { NX_EXIT(4, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(4); }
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
      goto L5;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(4, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[4] = nxret_;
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
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      s[4] = nxco_;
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
      s[4] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(5, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(4, BENDER_NATIVE_VM);
  } }
L5:;
NX_TICK();
{ Bender nxcallee_ = s[2];
  if (f->stack_overflowed) { NX_EXIT(5, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(5); }
  Bender nxargv_[1]; nxargv_[0] = bender_wrap_integer(1);
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[5] = nxpred_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(5, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      s[5] = nxco_;
      f->stacktop = f->stackstart;
      goto L6;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(5); }
      if (bender_native_poll(1)) { NX_EXIT(5, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 5);
      s = f->data + f->frame;
      s[5] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(6, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(5, BENDER_NATIVE_VM);
  } }
L6:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(6); }
f->data[f->stacktop++] = s[5];
f->data[f->stacktop++] = s[0];
L7:;
NX_TICK();
s[6] = d->constants[0]; NX_RETIRE(7);
L8:;
NX_TICK();
{ Bender nxcallee_ = s[6];
  if (f->stack_overflowed) { NX_EXIT(8, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[7] = nxpred_;
      f->stacktop = f->stackstart;
      goto L9;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(8, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(8, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(8, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[7] = nxret_;
      f->stacktop = f->stackstart;
      goto L9;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(8, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[7] = nxret_;
      f->stacktop = f->stackstart;
      goto L9;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(8, BENDER_NATIVE_INTERRUPT); }
      s[7] = nxco_;
      f->stacktop = f->stackstart;
      goto L9;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(8, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 8);
      s = f->data + f->frame;
      s[7] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(9, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(8, BENDER_NATIVE_VM);
  } }
L9:;
{ Bender nxlen_receiver_ = s[7]; int32_t nxlen_;
switch (bender_type(nxlen_receiver_)) {
case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD:
  nxlen_ = bender_string_length(bender_unwrap_string(nxlen_receiver_)); break;
case BENDER_ARRAY: nxlen_ = bender_unwrap_array(nxlen_receiver_)->count; break;
case BENDER_BUFFER: nxlen_ = bender_unwrap_buffer(nxlen_receiver_)->count; break;
case BENDER_TUPLE: nxlen_ = bender_tuple_length(bender_unwrap_tuple(nxlen_receiver_)); break;
case BENDER_STRUCT: nxlen_ = bender_struct_length(bender_unwrap_struct(nxlen_receiver_)); break;
case BENDER_TABLE: nxlen_ = bender_unwrap_table(nxlen_receiver_)->count; break;
default: NX_BOUNDARY(9); }
s[5] = bender_wrap_integer(nxlen_); NX_TICK(); NX_RETIRE(9); }
L10:;
NX_TICK();
s[7] = d->constants[1]; NX_RETIRE(10);
L11:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(11); }
f->data[f->stacktop++] = s[4];
f->data[f->stacktop++] = s[7];
f->data[f->stacktop++] = s[5];
L12:;
NX_TICK();
s[6] = d->constants[2]; NX_RETIRE(12);
L13:;
NX_TICK();
{ Bender nxcallee_ = s[6];
  if (f->stack_overflowed) { NX_EXIT(13, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[7] = nxpred_;
      f->stacktop = f->stackstart;
      goto L14;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(13, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[7] = nxret_;
      f->stacktop = f->stackstart;
      goto L14;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[7] = nxret_;
      f->stacktop = f->stackstart;
      goto L14;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(13, BENDER_NATIVE_INTERRUPT); }
      s[7] = nxco_;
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
      s[7] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(14, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(13, BENDER_NATIVE_VM);
  } }
L14:;
NX_TICK();
s[5] = d->constants[3]; NX_RETIRE(14);
L15:;
NX_TICK();
{ Bender nxcallee_ = s[5];
  if (f->stack_overflowed) { NX_EXIT(15, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(15); }
  Bender nxargv_[1]; nxargv_[0] = s[7];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[4] = nxpred_;
      f->stacktop = f->stackstart;
      goto L16;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(15, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(15, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(15, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L16;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(15, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L16;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(15, BENDER_NATIVE_INTERRUPT); }
      s[4] = nxco_;
      f->stacktop = f->stackstart;
      goto L16;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(15); }
      if (bender_native_poll(1)) { NX_EXIT(15, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 15);
      s = f->data + f->frame;
      s[4] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(16, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(15, BENDER_NATIVE_VM);
  } }
L16:;
NX_TICK();
{ Bender nds_ = s[1]; Bender nkey_ = s[3];
  int32_t nxi_ = -1;
  if (bender_checktype(nkey_, BENDER_NIL)) nxi_ = 0;
  else if (bender_checkint(nkey_)) {
    int32_t nxn_ = bender_unwrap_integer(nkey_);
    nxi_ = (nxn_ == INT32_MAX) ? -1 : nxn_ + 1;
  }
  else { NX_BOUNDARY(16); }
  int32_t nxl_ = -1;
  if (bender_checktype(nds_, BENDER_ARRAY)) nxl_ = bender_unwrap_array(nds_)->count;
  else if (bender_checktype(nds_, BENDER_TUPLE)) nxl_ = bender_tuple_length(bender_unwrap_tuple(nds_));
  else if (bender_checktype(nds_, BENDER_STRING)) nxl_ = bender_string_length(bender_unwrap_string(nds_));
  else if (bender_checktype(nds_, BENDER_BUFFER)) nxl_ = bender_unwrap_buffer(nds_)->count;
  else { NX_BOUNDARY(16); }
  s[3] = ((nxi_ >= 0 && nxi_ < nxl_) ? bender_wrap_integer(nxi_) : bender_wrap_nil()); }
L17:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(17,BENDER_NATIVE_INTERRUPT);
goto L2;
L18:;
NX_BOUNDARY(18);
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
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,19,8,2,2,2,1625030656,4,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_2_retired[64];
static BENDER_THREAD_LOCAL uint8_t nx_2_retired_overflow[64];
#endif
static const uint32_t nx_2_words[] = {44,65836,65586,131372,65589,319,197164,262956,66603,67306035,1349,328492,328498,581,394028,459820,33817395,262956,817,1349,524844,132403,590636,197173,328492,263212,262962,1349,525100,33752371,590892,262965,656428,50595156,328511,16778285,263474,1581,394293,722732,460341,329499,33556525,2344,151521865,723487,168298810,34147155,17370195,118229811,593196,855605,658220,235603796,168299081,4294964764,723500,17434708,723244,50924116,461119,2353,723756,2870};
static const BenderNativeConstant nx_2_constants[] = {
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{BENDER_NIL,0}};
static const uint64_t nx_2_mask[] = {0x1041fe0c1111c0e3};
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
case 60: goto L60;
case 61: goto L61;
case 62: goto L62;
case 63: goto L63;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[0] = d->constants[0]; NX_RETIRE(0);
L1:;
NX_TICK();
s[1] = d->constants[1]; NX_RETIRE(1);
L2:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(2); }
f->data[f->stacktop++] = s[0];
f->data[f->stacktop++] = s[1];
L3:;
NX_TICK();
s[1] = d->constants[2]; NX_RETIRE(3);
L4:;
NX_TICK();
{ Bender nxcallee_ = s[1];
  if (f->stack_overflowed) { NX_EXIT(4, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[0] = nxpred_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(4, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[0] = nxret_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[0] = nxret_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      s[0] = nxco_;
      f->stacktop = f->stackstart;
      goto L5;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(4, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 4);
      s = f->data + f->frame;
      s[0] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(5, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(4, BENDER_NATIVE_VM);
  } }
L5:;
{ Bender nxlen_receiver_ = s[0]; int32_t nxlen_;
switch (bender_type(nxlen_receiver_)) {
case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD:
  nxlen_ = bender_string_length(bender_unwrap_string(nxlen_receiver_)); break;
case BENDER_ARRAY: nxlen_ = bender_unwrap_array(nxlen_receiver_)->count; break;
case BENDER_BUFFER: nxlen_ = bender_unwrap_buffer(nxlen_receiver_)->count; break;
case BENDER_TUPLE: nxlen_ = bender_tuple_length(bender_unwrap_tuple(nxlen_receiver_)); break;
case BENDER_STRUCT: nxlen_ = bender_struct_length(bender_unwrap_struct(nxlen_receiver_)); break;
case BENDER_TABLE: nxlen_ = bender_unwrap_table(nxlen_receiver_)->count; break;
default: NX_BOUNDARY(5); }
s[1] = bender_wrap_integer(nxlen_); NX_TICK(); NX_RETIRE(5); }
L6:;
NX_TICK();
s[2] = d->constants[3]; NX_RETIRE(6);
L7:;
NX_TICK();
s[3] = d->constants[4]; NX_RETIRE(7);
L8:;
NX_TICK();
s[4] = bender_wrap_integer(1); NX_RETIRE(8);
L9:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(9); }
f->data[f->stacktop++] = s[2];
f->data[f->stacktop++] = s[3];
f->data[f->stacktop++] = s[4];
L10:;
NX_BOUNDARY(10); /* mktup: VM executes once */
L11:;
NX_TICK();
s[3] = d->constants[5]; NX_RETIRE(11);
L12:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(12); }
f->data[f->stacktop++] = s[3];
f->data[f->stacktop++] = s[5];
L13:;
NX_BOUNDARY(13); /* mktup: VM executes once */
L14:;
NX_TICK();
s[3] = d->constants[6]; NX_RETIRE(14);
L15:;
NX_TICK();
s[4] = d->constants[7]; NX_RETIRE(15);
L16:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(16); }
f->data[f->stacktop++] = s[3];
f->data[f->stacktop++] = s[4];
f->data[f->stacktop++] = s[2];
L17:;
NX_TICK();
s[3] = d->constants[4]; NX_RETIRE(17);
L18:;
NX_TICK();
if (f->stacktop + 1 > f->maxstack || f->stacktop + 1 > f->capacity) { NX_BOUNDARY(18); }
f->data[f->stacktop++] = s[3];
L19:;
NX_BOUNDARY(19); /* mktup: VM executes once */
L20:;
NX_TICK();
s[2] = d->constants[8]; NX_RETIRE(20);
L21:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(21); }
f->data[f->stacktop++] = s[5];
f->data[f->stacktop++] = s[2];
f->data[f->stacktop++] = s[0];
L22:;
NX_TICK();
s[3] = d->constants[9]; NX_RETIRE(22);
L23:;
NX_TICK();
{ Bender nxcallee_ = s[3];
  if (f->stack_overflowed) { NX_EXIT(23, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[2] = nxpred_;
      f->stacktop = f->stackstart;
      goto L24;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(23, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(23, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(23, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[2] = nxret_;
      f->stacktop = f->stackstart;
      goto L24;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(23, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[2] = nxret_;
      f->stacktop = f->stackstart;
      goto L24;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(23, BENDER_NATIVE_INTERRUPT); }
      s[2] = nxco_;
      f->stacktop = f->stackstart;
      goto L24;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(23, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 23);
      s = f->data + f->frame;
      s[2] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(24, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(23, BENDER_NATIVE_VM);
  } }
L24:;
NX_TICK();
s[3] = d->constants[5]; NX_RETIRE(24);
L25:;
NX_TICK();
s[4] = d->constants[4]; NX_RETIRE(25);
L26:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(26); }
f->data[f->stacktop++] = s[3];
f->data[f->stacktop++] = s[4];
L27:;
NX_BOUNDARY(27); /* mktup: VM executes once */
L28:;
NX_TICK();
s[3] = d->constants[8]; NX_RETIRE(28);
L29:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(29); }
f->data[f->stacktop++] = s[5];
f->data[f->stacktop++] = s[3];
f->data[f->stacktop++] = s[2];
L30:;
NX_TICK();
s[4] = d->constants[9]; NX_RETIRE(30);
L31:;
NX_TICK();
{ Bender nxcallee_ = s[4];
  if (f->stack_overflowed) { NX_EXIT(31, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[3] = nxpred_;
      f->stacktop = f->stackstart;
      goto L32;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(31, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(31, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(31, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[3] = nxret_;
      f->stacktop = f->stackstart;
      goto L32;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(31, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[3] = nxret_;
      f->stacktop = f->stackstart;
      goto L32;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(31, BENDER_NATIVE_INTERRUPT); }
      s[3] = nxco_;
      f->stacktop = f->stackstart;
      goto L32;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(31, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 31);
      s = f->data + f->frame;
      s[3] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(32, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(31, BENDER_NATIVE_VM);
  } }
L32:;
NX_TICK();
s[4] = d->constants[10]; NX_RETIRE(32);
L33:;
NX_TICK();
{ Bender nxcallee_ = s[4];
  if (f->stack_overflowed) { NX_EXIT(33, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(33); }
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
      goto L34;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(33, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(33, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(33, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L34;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(33, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L34;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(33, BENDER_NATIVE_INTERRUPT); }
      s[5] = nxco_;
      f->stacktop = f->stackstart;
      goto L34;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(33); }
      if (bender_native_poll(1)) { NX_EXIT(33, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 33);
      s = f->data + f->frame;
      s[5] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(34, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(33, BENDER_NATIVE_VM);
  } }
L34:;
{ Bender nxlen_receiver_ = s[5]; int32_t nxlen_;
switch (bender_type(nxlen_receiver_)) {
case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD:
  nxlen_ = bender_string_length(bender_unwrap_string(nxlen_receiver_)); break;
case BENDER_ARRAY: nxlen_ = bender_unwrap_array(nxlen_receiver_)->count; break;
case BENDER_BUFFER: nxlen_ = bender_unwrap_buffer(nxlen_receiver_)->count; break;
case BENDER_TUPLE: nxlen_ = bender_tuple_length(bender_unwrap_tuple(nxlen_receiver_)); break;
case BENDER_STRUCT: nxlen_ = bender_struct_length(bender_unwrap_struct(nxlen_receiver_)); break;
case BENDER_TABLE: nxlen_ = bender_unwrap_table(nxlen_receiver_)->count; break;
default: NX_BOUNDARY(34); }
s[3] = bender_wrap_integer(nxlen_); NX_TICK(); NX_RETIRE(34); }
L35:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(35); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 1 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(35); }
s[4] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 1] : nxenv_->as.values[1];
NX_TICK(); NX_RETIRE(35); }
L36:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(36); }
f->data[f->stacktop++] = s[5];
f->data[f->stacktop++] = s[4];
L37:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(37); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 0 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(37); }
s[6] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 0] : nxenv_->as.values[0];
NX_TICK(); NX_RETIRE(37); }
L38:;
NX_TICK();
{ Bender nxcallee_ = s[6];
  if (f->stack_overflowed) { NX_EXIT(38, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[4] = nxpred_;
      f->stacktop = f->stackstart;
      goto L39;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(38, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(38, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(38, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L39;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(38, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L39;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(38, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, f->data + f->stackstart);
      s[4] = nxret_;
      f->stacktop = f->stackstart;
      goto L39;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(38, BENDER_NATIVE_INTERRUPT); }
      s[4] = nxco_;
      f->stacktop = f->stackstart;
      goto L39;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(38, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 38);
      s = f->data + f->frame;
      s[4] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(39, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(38, BENDER_NATIVE_VM);
  } }
L39:;
NX_TICK();
s[7] = d->constants[11]; NX_RETIRE(39);
L40:;
NX_TICK();
{ Bender nxcallee_ = s[7];
  if (f->stack_overflowed) { NX_EXIT(40, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[6] = nxpred_;
      f->stacktop = f->stackstart;
      goto L41;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(40, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(40, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(40, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[6] = nxret_;
      f->stacktop = f->stackstart;
      goto L41;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(40, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[6] = nxret_;
      f->stacktop = f->stackstart;
      goto L41;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(40, BENDER_NATIVE_INTERRUPT); }
      s[6] = nxco_;
      f->stacktop = f->stackstart;
      goto L41;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(40, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 40);
      s = f->data + f->frame;
      s[6] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(41, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(40, BENDER_NATIVE_VM);
  } }
L41:;
NX_TICK();
s[7] = s[5]; NX_RETIRE(41);
L42:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(42); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 2 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(42); }
s[8] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 2] : nxenv_->as.values[2];
NX_TICK(); NX_RETIRE(42); }
L43:;
NX_TICK();
s[9] = bender_wrap_nil(); NX_RETIRE(43);
L44:;
NX_TICK();
{ Bender nds_ = s[8]; Bender nkey_ = s[9];
  int32_t nxi_ = -1;
  if (bender_checktype(nkey_, BENDER_NIL)) nxi_ = 0;
  else if (bender_checkint(nkey_)) {
    int32_t nxn_ = bender_unwrap_integer(nkey_);
    nxi_ = (nxn_ == INT32_MAX) ? -1 : nxn_ + 1;
  }
  else { NX_BOUNDARY(44); }
  int32_t nxl_ = -1;
  if (bender_checktype(nds_, BENDER_ARRAY)) nxl_ = bender_unwrap_array(nds_)->count;
  else if (bender_checktype(nds_, BENDER_TUPLE)) nxl_ = bender_tuple_length(bender_unwrap_tuple(nds_));
  else if (bender_checktype(nds_, BENDER_STRING)) nxl_ = bender_string_length(bender_unwrap_string(nds_));
  else if (bender_checktype(nds_, BENDER_BUFFER)) nxl_ = bender_unwrap_buffer(nds_)->count;
  else { NX_BOUNDARY(44); }
  s[10] = ((nxi_ >= 0 && nxi_ < nxl_) ? bender_wrap_integer(nxi_) : bender_wrap_nil()); }
L45:;
NX_TICK();
if (bender_checktype(s[10], BENDER_NIL)) {
goto L56;
}
L46:;
NX_TICK();
{ Bender nxds_ = s[8];
if (!bender_checktype(s[10], BENDER_NUMBER)) { NX_BOUNDARY(46); }
double nxk_ = bender_unwrap_number(s[10]); int32_t nxi_ = (int32_t) nxk_;
if (nxk_ != (double) nxi_ || nxi_ < 0) { NX_BOUNDARY(46); }
if (bender_checktype(nxds_, BENDER_ARRAY)) {
  BenderArray *nxa_ = bender_unwrap_array(nxds_);
  if (nxi_ >= nxa_->count) { NX_BOUNDARY(46); }
  s[9] = nxa_->data[nxi_];
} else if (bender_checktype(nxds_, BENDER_TUPLE)) {
  const Bender *nxt_ = bender_unwrap_tuple(nxds_);
  if (nxi_ >= bender_tuple_length(nxt_)) { NX_BOUNDARY(46); }
  s[9] = nxt_[nxi_];
} else { NX_BOUNDARY(46); } }
L47:;
NX_TICK();
{ Bender nxcallee_ = s[9];
  if (f->stack_overflowed) { NX_EXIT(47, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(47); }
  Bender nxargv_[1]; nxargv_[0] = bender_wrap_integer(2);
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[11] = nxpred_;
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
      s[11] = nxret_;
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
      s[11] = nxret_;
      f->stacktop = f->stackstart;
      goto L48;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[11] = nxret_;
      f->stacktop = f->stackstart;
      goto L48;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(47, BENDER_NATIVE_INTERRUPT); }
      s[11] = nxco_;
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
      s[11] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(48, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(47, BENDER_NATIVE_VM);
  } }
L48:;
NX_TICK();
{ Bender nxcallee_ = s[9];
  if (f->stack_overflowed) { NX_EXIT(48, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(48); }
  Bender nxargv_[1]; nxargv_[0] = bender_wrap_integer(1);
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[12] = nxpred_;
      f->stacktop = f->stackstart;
      goto L49;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(48, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(48, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(48, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[12] = nxret_;
      f->stacktop = f->stackstart;
      goto L49;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(48, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[12] = nxret_;
      f->stacktop = f->stackstart;
      goto L49;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(48, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, nxargv_);
      s[12] = nxret_;
      f->stacktop = f->stackstart;
      goto L49;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(48, BENDER_NATIVE_INTERRUPT); }
      s[12] = nxco_;
      f->stacktop = f->stackstart;
      goto L49;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(48); }
      if (bender_native_poll(1)) { NX_EXIT(48, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 48);
      s = f->data + f->frame;
      s[12] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(49, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(48, BENDER_NATIVE_VM);
  } }
L49:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(49); }
f->data[f->stacktop++] = s[11];
f->data[f->stacktop++] = s[12];
f->data[f->stacktop++] = s[7];
L50:;
NX_TICK();
s[13] = d->constants[9]; NX_RETIRE(50);
L51:;
NX_TICK();
{ Bender nxcallee_ = s[13];
  if (f->stack_overflowed) { NX_EXIT(51, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[14] = nxpred_;
      f->stacktop = f->stackstart;
      goto L52;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(51, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(51, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(51, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[14] = nxret_;
      f->stacktop = f->stackstart;
      goto L52;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(51, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[14] = nxret_;
      f->stacktop = f->stackstart;
      goto L52;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(51, BENDER_NATIVE_INTERRUPT); }
      s[14] = nxco_;
      f->stacktop = f->stackstart;
      goto L52;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(51, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 51);
      s = f->data + f->frame;
      s[14] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(52, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(51, BENDER_NATIVE_VM);
  } }
L52:;
NX_TICK();
s[11] = d->constants[10]; NX_RETIRE(52);
L53:;
NX_TICK();
{ Bender nxcallee_ = s[11];
  if (f->stack_overflowed) { NX_EXIT(53, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(53); }
  Bender nxargv_[1]; nxargv_[0] = s[14];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[7] = nxpred_;
      f->stacktop = f->stackstart;
      goto L54;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(53, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(53, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(53, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[7] = nxret_;
      f->stacktop = f->stackstart;
      goto L54;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(53, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[7] = nxret_;
      f->stacktop = f->stackstart;
      goto L54;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(53, BENDER_NATIVE_INTERRUPT); }
      s[7] = nxco_;
      f->stacktop = f->stackstart;
      goto L54;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(53); }
      if (bender_native_poll(1)) { NX_EXIT(53, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 53);
      s = f->data + f->frame;
      s[7] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(54, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(53, BENDER_NATIVE_VM);
  } }
L54:;
NX_TICK();
{ Bender nds_ = s[8]; Bender nkey_ = s[10];
  int32_t nxi_ = -1;
  if (bender_checktype(nkey_, BENDER_NIL)) nxi_ = 0;
  else if (bender_checkint(nkey_)) {
    int32_t nxn_ = bender_unwrap_integer(nkey_);
    nxi_ = (nxn_ == INT32_MAX) ? -1 : nxn_ + 1;
  }
  else { NX_BOUNDARY(54); }
  int32_t nxl_ = -1;
  if (bender_checktype(nds_, BENDER_ARRAY)) nxl_ = bender_unwrap_array(nds_)->count;
  else if (bender_checktype(nds_, BENDER_TUPLE)) nxl_ = bender_tuple_length(bender_unwrap_tuple(nds_));
  else if (bender_checktype(nds_, BENDER_STRING)) nxl_ = bender_string_length(bender_unwrap_string(nds_));
  else if (bender_checktype(nds_, BENDER_BUFFER)) nxl_ = bender_unwrap_buffer(nds_)->count;
  else { NX_BOUNDARY(54); }
  s[10] = ((nxi_ >= 0 && nxi_ < nxl_) ? bender_wrap_integer(nxi_) : bender_wrap_nil()); }
L55:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(55,BENDER_NATIVE_INTERRUPT);
goto L45;
L56:;
NX_TICK();
s[10] = d->constants[11]; NX_RETIRE(56);
L57:;
NX_TICK();
{ Bender nxcallee_ = s[10];
  if (f->stack_overflowed) { NX_EXIT(57, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(57); }
  Bender nxargv_[1]; nxargv_[0] = s[1];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[8] = nxpred_;
      f->stacktop = f->stackstart;
      goto L58;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(57, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(57, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(57, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L58;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(57, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L58;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(57, BENDER_NATIVE_INTERRUPT); }
      s[8] = nxco_;
      f->stacktop = f->stackstart;
      goto L58;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(57); }
      if (bender_native_poll(1)) { NX_EXIT(57, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 57);
      s = f->data + f->frame;
      s[8] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(58, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(57, BENDER_NATIVE_VM);
  } }
L58:;
NX_TICK();
s[9] = d->constants[11]; NX_RETIRE(58);
L59:;
NX_TICK();
{ Bender nxcallee_ = s[9];
  if (f->stack_overflowed) { NX_EXIT(59, BENDER_NATIVE_VM); }
  if (f->stacktop != f->stackstart || f->stacktop + 1 > f->maxstack) { NX_BOUNDARY(59); }
  Bender nxargv_[1]; nxargv_[0] = s[3];
  int32_t nxargc_ = 1;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, nxargv_, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[10] = nxpred_;
      f->stacktop = f->stackstart;
      goto L60;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(59, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(59, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, nxargv_)) {
      if (bender_native_poll(1)) { NX_EXIT(59, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, nxargv_);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L60;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, nxargv_, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(59, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, nxargv_, nxbytes_, nxlen_);
      s[10] = nxret_;
      f->stacktop = f->stackstart;
      goto L60;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, nxargv_, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(59, BENDER_NATIVE_INTERRUPT); }
      s[10] = nxco_;
      f->stacktop = f->stackstart;
      goto L60;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (f->stacktop + 1 > f->capacity) { NX_BOUNDARY(59); }
      if (bender_native_poll(1)) { NX_EXIT(59, BENDER_NATIVE_INTERRUPT); }
      f->data[f->stacktop++] = nxargv_[0];
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 59);
      s = f->data + f->frame;
      s[10] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(60, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(59, BENDER_NATIVE_VM);
  } }
L60:;
{ Bender nxlen_receiver_ = s[7]; int32_t nxlen_;
switch (bender_type(nxlen_receiver_)) {
case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD:
  nxlen_ = bender_string_length(bender_unwrap_string(nxlen_receiver_)); break;
case BENDER_ARRAY: nxlen_ = bender_unwrap_array(nxlen_receiver_)->count; break;
case BENDER_BUFFER: nxlen_ = bender_unwrap_buffer(nxlen_receiver_)->count; break;
case BENDER_TUPLE: nxlen_ = bender_tuple_length(bender_unwrap_tuple(nxlen_receiver_)); break;
case BENDER_STRUCT: nxlen_ = bender_struct_length(bender_unwrap_struct(nxlen_receiver_)); break;
case BENDER_TABLE: nxlen_ = bender_unwrap_table(nxlen_receiver_)->count; break;
default: NX_BOUNDARY(60); }
s[9] = bender_wrap_integer(nxlen_); NX_TICK(); NX_RETIRE(60); }
L61:;
NX_TICK();
if (f->stacktop + 1 > f->maxstack || f->stacktop + 1 > f->capacity) { NX_BOUNDARY(61); }
f->data[f->stacktop++] = s[9];
L62:;
NX_TICK();
s[11] = d->constants[11]; NX_RETIRE(62);
L63:;
NX_BOUNDARY(63); /* tcall: VM executes once */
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
static const BenderNativeCode nx_2_code = {nx_2,nx_2_words,nx_2_constants,nx_2_mask,64,15,0,0,2147483647,1625030656,12,1};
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
        {1,"count-patterns",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},
{2,"main",nx_2_entries,nx_2_ops,nx_2_vmexits,nx_2_conts},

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
