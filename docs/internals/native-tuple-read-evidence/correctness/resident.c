#if !defined(BENDER_NATIVE_TUPLE_READ) || BENDER_NATIVE_TUPLE_READ
#include <float.h>
#include <math.h>
#endif
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_900_entries, nx_900_edges, nx_900_fallbacks, nx_900_ops, nx_900_vmexits, nx_900_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_900_retired[9];
static BENDER_THREAD_LOCAL uint8_t nx_900_retired_overflow[9];
#endif
static const uint32_t nx_900_words[] = {555,811,16909347,328734,33555771,84083462,16908805,4294966044,771};
static const BenderNativeConstant nx_900_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_900_mask[] = {0x00000000000001ff};
static BenderNativeStep nx_900(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_900_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_900_edges += nxl_edges_; nx_900_fallbacks += nxl_fallbacks_; nx_900_ops += nxl_ops_; nx_900_vmexits += nxl_vmexits_; nx_900_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_900_retired[K] == UINT64_MAX) nx_900_retired_overflow[K] = 1; else nx_900_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_TUPLE_READ) || BENDER_NATIVE_TUPLE_READ)
{
    if (!bender_checktype(s[0], BENDER_TUPLE) ||
        !bender_checktype(s[1], BENDER_NUMBER) ||
        !bender_checktype(s[2], BENDER_NUMBER) ||
        !bender_checktype(s[3], BENDER_NUMBER)) {
        NX_FALLBACK(); goto nxtr_generic2_;
    }
    const Bender *nxtr_tuple_ = bender_unwrap_tuple(s[0]);
    double nxtr_nd_ = bender_unwrap_number(s[1]);
    double nxtr_id_ = bender_unwrap_number(s[2]);
    double nxtr_sum_ = bender_unwrap_number(s[3]);
    if (!(nxtr_nd_ >= 0.0 && nxtr_nd_ <= bender_tuple_length(nxtr_tuple_) &&
          nxtr_id_ >= 0.0 && nxtr_id_ <= nxtr_nd_ && isfinite(nxtr_sum_))) {
        NX_FALLBACK(); goto nxtr_generic2_;
    }
    /* Range tests above exclude NaN, infinity and unrepresentable casts. */
    int32_t nxtr_n_ = (int32_t)nxtr_nd_;
    int32_t nxtr_i_ = (int32_t)nxtr_id_;
    if ((double)nxtr_n_ != nxtr_nd_ || (double)nxtr_i_ != nxtr_id_) {
        NX_FALLBACK(); goto nxtr_generic2_;
    }
    Bender nxtr_element_ = bender_wrap_nil();
    int nxtr_dirty_ = 0;
#ifdef BENDER_NATIVE_TUPLE_READ_HOOK
    BENDER_NATIVE_TUPLE_READ_HOOK(2);
#endif
    for (;;) {
        int nxtr_taken_ = nxtr_i_ < nxtr_n_;
        NX_TICK(); NX_RETIRE(2);
        NX_TICK(); NX_RETIRE(3);
        if (!nxtr_taken_) break;
        /* Invariant 0 <= i < n <= length; every iteration reads exactly once. */
        nxtr_element_ = nxtr_tuple_[nxtr_i_];
        NX_TICK(); NX_RETIRE(4);
        if (!bender_checktype(nxtr_element_, BENDER_NUMBER)) {
            if (nxtr_dirty_) {
                s[2] = bender_wrap_integer(nxtr_i_);
                s[3] = bender_wrap_number(nxtr_sum_);
            }
            s[4] = bender_wrap_true();
            s[5] = nxtr_element_;
            NX_FALLBACK(); NX_BOUNDARY(5);
        }
        nxtr_sum_ = nxtr_sum_ + bender_unwrap_number(nxtr_element_);
        NX_TICK(); NX_RETIRE(5);
        if (!isfinite(nxtr_sum_)) {
            if (nxtr_dirty_) s[2] = bender_wrap_integer(nxtr_i_);
            s[3] = bender_wrap_number(nxtr_sum_);
            s[4] = bender_wrap_true();
            s[5] = nxtr_element_;
            NX_FALLBACK(); NX_BOUNDARY(6);
        }
        ++nxtr_i_;
        nxtr_dirty_ = 1;
        NX_TICK(); NX_RETIRE(6);
        NX_TICK(); NX_EDGE();
        if (bender_native_poll(1)) {
            s[2] = bender_wrap_integer(nxtr_i_);
            s[3] = bender_wrap_number(nxtr_sum_);
            s[4] = bender_wrap_true();
            s[5] = nxtr_element_;
            NX_EXIT(7,BENDER_NATIVE_INTERRUPT);
        }
        NX_RETIRE(7);
    }
    if (nxtr_dirty_) {
        s[2] = bender_wrap_integer(nxtr_i_);
        s[3] = bender_wrap_number(nxtr_sum_);
        s[5] = nxtr_element_;
    }
    s[4] = bender_wrap_false();
    NX_BOUNDARY(8);
}
nxtr_generic2_:;
#endif
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[2]) < bender_unwrap_number(s[1]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L8;
}
L4:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[2];
  if (bender_checktype(nxds_, BENDER_ARRAY)) {
    BenderArray *nxa_ = bender_unwrap_array(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[5] = ((uint32_t)nxi_ < (uint32_t)nxa_->count) ? nxa_->data[nxi_] : bender_wrap_nil();
    } else s[5] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_TUPLE)) {
    const Bender *nxt_ = bender_unwrap_tuple(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[5] = ((uint32_t)nxi_ < (uint32_t)bender_tuple_length(nxt_)) ? nxt_[nxi_] : bender_wrap_nil();
    } else s[5] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_BUFFER)) {
    BenderBuffer *nxb_ = bender_unwrap_buffer(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[5] = ((uint32_t)nxi_ < (uint32_t)nxb_->count) ? bender_wrap_integer(nxb_->data[nxi_]) : bender_wrap_nil();
    } else s[5] = bender_wrap_nil();
  } else {
    Bender nxout_;
    if (bender_native_table_get_fast(nxds_, nxkey_, &nxout_)) s[5] = nxout_;
    else NX_BOUNDARY(4);
  } }
L5:;
NX_TICK();
NX_NUM(3,5);
NX_NUM(5,5);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[5]));
L6:;
NX_TICK();
NX_NUM(2,6);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + (double)(1));
L7:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(7,BENDER_NATIVE_INTERRUPT);
goto L2;
L8:;
NX_BOUNDARY(8);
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
static const BenderNativeCode nx_900_code = {nx_900,nx_900_words,nx_900_constants,nx_900_mask,9,6,2,2,2,1625030656,0,1};
