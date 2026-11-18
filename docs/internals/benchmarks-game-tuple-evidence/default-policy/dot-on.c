#if !defined(BENDER_NATIVE_TUPLE_DOT) || BENDER_NATIVE_TUPLE_DOT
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
static BENDER_THREAD_LOCAL uint64_t nx_920_entries, nx_920_edges, nx_920_fallbacks, nx_920_ops, nx_920_vmexits, nx_920_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_920_retired[11];
static BENDER_THREAD_LOCAL uint8_t nx_920_retired_overflow[11];
#endif
static const uint32_t nx_920_words[] = {811,1067,33752355,460062,50333243,50399035,117835786,134480902,16974597,4294965532,1027};
static const BenderNativeConstant nx_920_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_920_mask[] = {0x00000000000007ff};
static BenderNativeStep nx_920(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_920_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_920_edges += nxl_edges_; nx_920_fallbacks += nxl_fallbacks_; nx_920_ops += nxl_ops_; nx_920_vmexits += nxl_vmexits_; nx_920_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_920_retired[K] == UINT64_MAX) nx_920_retired_overflow[K] = 1; else nx_920_retired[K]++; } while (0)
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
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
#if FLT_EVAL_METHOD == 0 && (!defined(BENDER_NATIVE_TUPLE_DOT) || BENDER_NATIVE_TUPLE_DOT)
{
    if (!bender_checktype(s[0], BENDER_TUPLE) || !bender_checktype(s[1], BENDER_TUPLE) ||
        !bender_checktype(s[2], BENDER_NUMBER) || !bender_checktype(s[3], BENDER_NUMBER) ||
        !bender_checktype(s[4], BENDER_NUMBER)) {
        NX_FALLBACK(); goto nxtd_generic2_;
    }
    const Bender *nxtd_lhs_ = bender_unwrap_tuple(s[0]);
    const Bender *nxtd_rhs_ = bender_unwrap_tuple(s[1]);
    double nxtd_nd_ = bender_unwrap_number(s[2]);
    double nxtd_id_ = bender_unwrap_number(s[3]);
    double nxtd_sum_ = bender_unwrap_number(s[4]);
    if (!(nxtd_nd_ >= 0.0 && nxtd_nd_ <= bender_tuple_length(nxtd_lhs_) &&
          nxtd_nd_ <= bender_tuple_length(nxtd_rhs_) && nxtd_id_ >= 0.0 &&
          nxtd_id_ <= nxtd_nd_ && isfinite(nxtd_sum_))) {
        NX_FALLBACK(); goto nxtd_generic2_;
    }
    int32_t nxtd_n_ = (int32_t)nxtd_nd_, nxtd_i_ = (int32_t)nxtd_id_;
    if ((double)nxtd_n_ != nxtd_nd_ || (double)nxtd_i_ != nxtd_id_) {
        NX_FALLBACK(); goto nxtd_generic2_;
    }
    Bender nxtd_x_ = bender_wrap_nil(), nxtd_y_ = bender_wrap_nil();
    double nxtd_product_ = 0.0;
    int nxtd_dirty_ = 0;
#ifdef BENDER_NATIVE_TUPLE_DOT_HOOK
    BENDER_NATIVE_TUPLE_DOT_HOOK(2);
#endif
    for (;;) {
        int nxtd_taken_ = nxtd_i_ < nxtd_n_;
        NX_TICK(); NX_RETIRE(2);
        NX_TICK(); NX_RETIRE(3);
        if (!nxtd_taken_) break;
        nxtd_x_ = nxtd_lhs_[nxtd_i_]; NX_TICK(); NX_RETIRE(4);
        nxtd_y_ = nxtd_rhs_[nxtd_i_]; NX_TICK(); NX_RETIRE(5);
        if (!bender_checktype(nxtd_x_, BENDER_NUMBER) || !bender_checktype(nxtd_y_, BENDER_NUMBER) ||
                !isfinite(bender_unwrap_number(nxtd_x_)) || !isfinite(bender_unwrap_number(nxtd_y_))) {
            if (nxtd_dirty_) {
                s[3] = bender_wrap_integer(nxtd_i_); s[4] = bender_wrap_number(nxtd_sum_);
                s[8] = bender_wrap_number(nxtd_product_);
            }
            s[5] = bender_wrap_true(); s[6] = nxtd_x_; s[7] = nxtd_y_;
            NX_FALLBACK(); NX_BOUNDARY(6);
        }
        nxtd_product_ = bender_unwrap_number(nxtd_x_) * bender_unwrap_number(nxtd_y_);
        NX_TICK(); NX_RETIRE(6);
        if (!isfinite(nxtd_product_)) {
            if (nxtd_dirty_) {
                s[3] = bender_wrap_integer(nxtd_i_); s[4] = bender_wrap_number(nxtd_sum_);
            }
            s[5] = bender_wrap_true(); s[6] = nxtd_x_; s[7] = nxtd_y_;
            s[8] = bender_wrap_number(nxtd_product_);
            NX_FALLBACK(); NX_BOUNDARY(7);
        }
        nxtd_sum_ = nxtd_sum_ + nxtd_product_;
        NX_TICK(); NX_RETIRE(7);
        if (!isfinite(nxtd_sum_)) {
            if (nxtd_dirty_) s[3] = bender_wrap_integer(nxtd_i_);
            s[4] = bender_wrap_number(nxtd_sum_);
            s[5] = bender_wrap_true(); s[6] = nxtd_x_; s[7] = nxtd_y_;
            s[8] = bender_wrap_number(nxtd_product_);
            NX_FALLBACK(); NX_BOUNDARY(8);
        }
        ++nxtd_i_; nxtd_dirty_ = 1;
        NX_TICK(); NX_RETIRE(8);
        NX_TICK(); NX_EDGE();
        if (bender_native_poll(1)) {
            s[3] = bender_wrap_integer(nxtd_i_); s[4] = bender_wrap_number(nxtd_sum_);
            s[5] = bender_wrap_true(); s[6] = nxtd_x_; s[7] = nxtd_y_;
            s[8] = bender_wrap_number(nxtd_product_);
            NX_EXIT(9,BENDER_NATIVE_INTERRUPT);
        }
        NX_RETIRE(9);
    }
    if (nxtd_dirty_) {
        s[3] = bender_wrap_integer(nxtd_i_); s[4] = bender_wrap_number(nxtd_sum_);
        s[6] = nxtd_x_; s[7] = nxtd_y_; s[8] = bender_wrap_number(nxtd_product_);
    }
    s[5] = bender_wrap_false();
    NX_BOUNDARY(10);
}
nxtd_generic2_:;
#endif
NX_TICK();
NX_NUM(3,2);
NX_NUM(2,2);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[2]));
L3:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L10;
}
L4:;
NX_TICK();
{ Bender nxds_ = s[0]; Bender nxkey_ = s[3];
  if (bender_checktype(nxds_, BENDER_ARRAY)) {
    BenderArray *nxa_ = bender_unwrap_array(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[6] = ((uint32_t)nxi_ < (uint32_t)nxa_->count) ? nxa_->data[nxi_] : bender_wrap_nil();
    } else s[6] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_TUPLE)) {
    const Bender *nxt_ = bender_unwrap_tuple(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[6] = ((uint32_t)nxi_ < (uint32_t)bender_tuple_length(nxt_)) ? nxt_[nxi_] : bender_wrap_nil();
    } else s[6] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_BUFFER)) {
    BenderBuffer *nxb_ = bender_unwrap_buffer(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[6] = ((uint32_t)nxi_ < (uint32_t)nxb_->count) ? bender_wrap_integer(nxb_->data[nxi_]) : bender_wrap_nil();
    } else s[6] = bender_wrap_nil();
  } else {
    Bender nxout_;
    if (bender_native_table_get_fast(nxds_, nxkey_, &nxout_)) s[6] = nxout_;
    else NX_BOUNDARY(4);
  } }
L5:;
NX_TICK();
{ Bender nxds_ = s[1]; Bender nxkey_ = s[3];
  if (bender_checktype(nxds_, BENDER_ARRAY)) {
    BenderArray *nxa_ = bender_unwrap_array(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[7] = ((uint32_t)nxi_ < (uint32_t)nxa_->count) ? nxa_->data[nxi_] : bender_wrap_nil();
    } else s[7] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_TUPLE)) {
    const Bender *nxt_ = bender_unwrap_tuple(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[7] = ((uint32_t)nxi_ < (uint32_t)bender_tuple_length(nxt_)) ? nxt_[nxi_] : bender_wrap_nil();
    } else s[7] = bender_wrap_nil();
  } else if (bender_checktype(nxds_, BENDER_BUFFER)) {
    BenderBuffer *nxb_ = bender_unwrap_buffer(nxds_);
    if (bender_checkint(nxkey_)) {
      int32_t nxi_ = bender_unwrap_integer(nxkey_);
      s[7] = ((uint32_t)nxi_ < (uint32_t)nxb_->count) ? bender_wrap_integer(nxb_->data[nxi_]) : bender_wrap_nil();
    } else s[7] = bender_wrap_nil();
  } else {
    Bender nxout_;
    if (bender_native_table_get_fast(nxds_, nxkey_, &nxout_)) s[7] = nxout_;
    else NX_BOUNDARY(5);
  } }
L6:;
NX_TICK();
NX_NUM(6,6);
NX_NUM(7,6);
s[8] = bender_wrap_number(bender_unwrap_number(s[6]) * bender_unwrap_number(s[7]));
L7:;
NX_TICK();
NX_NUM(4,7);
NX_NUM(8,7);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[8]));
L8:;
NX_TICK();
NX_NUM(3,8);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L9:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(9,BENDER_NATIVE_INTERRUPT);
goto L2;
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
static const BenderNativeCode nx_920_code = {nx_920,nx_920_words,nx_920_constants,nx_920_mask,11,9,3,3,3,1625030656,0,1};
