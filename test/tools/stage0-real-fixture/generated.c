#include <bender-native-inline.h>
#include <bender-native-alloc.h>
#if BENDER_NATIVE_ALLOC_ABI != 2u
#error "regenerate: native alloc ABI changed"
#endif
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#if defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__
#error Native executors require NaN/inf semantics (no -ffinite-math-only)
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_970_entries, nx_970_edges, nx_970_fallbacks, nx_970_ops, nx_970_vmexits, nx_970_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_970_retired[3];
static BENDER_THREAD_LOCAL uint8_t nx_970_retired_overflow[3];
#endif
static const uint32_t nx_970_words[] = {337,259,28};
static const BenderNativeConstant nx_970_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_970_mask[] = {0x0000000000000007};
static BenderNativeStep nx_970(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
BenderNativePollCache nxpc_ = BENDER_NATIVE_POLL_CACHE_INIT; (void) nxpc_;
#ifndef bender_native_poll
#define NX_POLL_CACHED_ 1
#define bender_native_poll(C) bender_native_poll_cached(&nxpc_, (C))
#define bender_native_poll_room(N) bender_native_poll_room_cached(&nxpc_, (N))
#define bender_native_poll_consume(N) bender_native_poll_consume_cached(&nxpc_, (N))
#endif
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_970_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_970_edges += nxl_edges_; nx_970_fallbacks += nxl_fallbacks_; nx_970_ops += nxl_ops_; nx_970_vmexits += nxl_vmexits_; nx_970_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_970_retired[K] == UINT64_MAX) nx_970_retired_overflow[K] = 1; else nx_970_retired[K]++; } while (0)
#else
#define NX_RETIRE(K) ((void)0)
#endif
#if defined(BENDER_NATIVE_COMMIT_PROBE) && BENDER_NATIVE_COMMIT_PROBE
#define NX_ARRAY_PUT bender_native_array_put_fast_probe
#define NX_BUFFER_PUT bender_native_buffer_put_fast_probe
#define NX_TABLE_PUT bender_native_table_put_fast_probe
#define NX_COMMIT_NONE , 0, 0
#else
#define NX_ARRAY_PUT bender_native_array_put_inline
#define NX_BUFFER_PUT bender_native_buffer_put_inline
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
{ Bender nxsc_ = s[0];
  if (!bender_checktype(nxsc_, BENDER_ARRAY)) { NX_BOUNDARY(0); }
  BenderArray *nxa_ = bender_unwrap_array(nxsc_);
  int32_t nxn_ = f->stacktop - f->stackstart;
  if (nxn_ < 0 || nxa_->capacity < nxn_) { NX_BOUNDARY(0); }
  for (int32_t nxi_ = 0; nxi_ < nxn_; nxi_++) nxa_->data[nxi_] = f->data[f->stackstart + nxi_];
  if (BENDER_NA_UNLIKELY((nxa_->gc.flags & (BENDER_NA_MEM_OLD|BENDER_NA_MEM_REMEMBERED)) == BENDER_NA_MEM_OLD)) bender_native_gc_remember(nxa_);
  nxa_->count = nxn_;
  s[1] = nxsc_;
  f->stacktop = f->stackstart; }
L1:;
NX_BOUNDARY(1);
L2:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(2,BENDER_NATIVE_INTERRUPT);
goto L2;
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
#ifdef NX_POLL_CACHED_
#undef bender_native_poll
#undef bender_native_poll_room
#undef bender_native_poll_consume
#undef NX_POLL_CACHED_
#endif
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC pop_options
#endif
static const BenderNativeCode nx_970_code = {nx_970,nx_970_words,nx_970_constants,nx_970_mask,3,2,1,1,1,0,0,1};
