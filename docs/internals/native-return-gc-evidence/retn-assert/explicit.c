#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_500_entries, nx_500_edges, nx_500_fallbacks, nx_500_ops, nx_500_vmexits, nx_500_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_500_retired[8];
static BENDER_THREAD_LOCAL uint8_t nx_500_retired_overflow[8];
#endif
static const uint32_t nx_500_words[] = {539,811,16974884,263198,16908806,16974597,4294966300,515};
static const BenderNativeConstant nx_500_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_500_mask[] = {0x00000000000000ff};
static BenderNativeStep nx_500(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_500_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_500_edges += nxl_edges_; nx_500_fallbacks += nxl_fallbacks_; nx_500_ops += nxl_ops_; nx_500_vmexits += nxl_vmexits_; nx_500_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_500_retired[K] == UINT64_MAX) nx_500_retired_overflow[K] = 1; else nx_500_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = s[0]; NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(1));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L7;
}
L4:;
NX_TICK();
NX_NUM(2,4);
NX_NUM(1,4);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L5:;
NX_TICK();
NX_NUM(3,5);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L6:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(6,BENDER_NATIVE_INTERRUPT);
goto L2;
L7:;
NX_BOUNDARY(7);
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
static const BenderNativeCode nx_500_code = {nx_500,nx_500_words,nx_500_constants,nx_500_mask,8,5,2,2,2,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_501_entries, nx_501_edges, nx_501_fallbacks, nx_501_ops, nx_501_vmexits, nx_501_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_501_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_501_retired_overflow[6];
#endif
static const uint32_t nx_501_words[] = {555,16909092,197406,16908805,4294966556,4};
static const BenderNativeConstant nx_501_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_501_mask[] = {0x000000000000003f};
static BenderNativeStep nx_501(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_501_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_501_edges += nxl_edges_; nx_501_fallbacks += nxl_fallbacks_; nx_501_ops += nxl_ops_; nx_501_vmexits += nxl_vmexits_; nx_501_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_501_retired[K] == UINT64_MAX) nx_501_retired_overflow[K] = 1; else nx_501_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
NX_NUM(2,1);
s[3] = bender_wrap_boolean(bender_unwrap_number(s[2]) < (double)(1));
L2:;
NX_TICK();
if (!bender_truthy(s[3])) {
goto L5;
}
L3:;
NX_TICK();
NX_NUM(2,3);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L1;
L5:;
NX_BOUNDARY(5);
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
static const BenderNativeCode nx_501_code = {nx_501,nx_501_words,nx_501_constants,nx_501_mask,6,4,2,2,2,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_502_entries, nx_502_edges, nx_502_fallbacks, nx_502_ops, nx_502_vmexits, nx_502_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_502_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_502_retired_overflow[6];
#endif
static const uint32_t nx_502_words[] = {555,16909092,197406,16908805,4294966556,3};
static const BenderNativeConstant nx_502_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_502_mask[] = {0x000000000000003f};
static BenderNativeStep nx_502(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_502_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_502_edges += nxl_edges_; nx_502_fallbacks += nxl_fallbacks_; nx_502_ops += nxl_ops_; nx_502_vmexits += nxl_vmexits_; nx_502_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_502_retired[K] == UINT64_MAX) nx_502_retired_overflow[K] = 1; else nx_502_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
NX_NUM(2,1);
s[3] = bender_wrap_boolean(bender_unwrap_number(s[2]) < (double)(1));
L2:;
NX_TICK();
if (!bender_truthy(s[3])) {
goto L5;
}
L3:;
NX_TICK();
NX_NUM(2,3);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L1;
L5:;
NX_BOUNDARY(5);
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
static const BenderNativeCode nx_502_code = {nx_502,nx_502_words,nx_502_constants,nx_502_mask,6,4,2,2,2,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_503_entries, nx_503_edges, nx_503_fallbacks, nx_503_ops, nx_503_vmexits, nx_503_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_503_retired[13];
static BENDER_THREAD_LOCAL uint8_t nx_503_retired_overflow[13];
#endif
static const uint32_t nx_503_words[] = {197659,1320,1579,17172260,329502,131378,1333,17171973,4294966044,16910085,67568947,2117,2051};
static const BenderNativeConstant nx_503_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_503_mask[] = {0x0000000000001fff};
static BenderNativeStep nx_503(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_503_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_503_edges += nxl_edges_; nx_503_fallbacks += nxl_fallbacks_; nx_503_ops += nxl_ops_; nx_503_vmexits += nxl_vmexits_; nx_503_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_503_retired[K] == UINT64_MAX) nx_503_retired_overflow[K] = 1; else nx_503_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[4] = s[3]; NX_RETIRE(0);
L1:;
NX_TICK();
s[5] = bender_wrap_nil(); NX_RETIRE(1);
L2:;
NX_TICK();
s[6] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(6,3);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[6]) < (double)(1));
L4:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L9;
}
L5:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(5); }
f->data[f->stacktop++] = s[1];
f->data[f->stacktop++] = s[2];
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
      s[5] = nxpred_;
      f->stacktop = f->stackstart;
      goto L7;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(6, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L7;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L7;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, f->data + f->stackstart);
      s[5] = nxret_;
      f->stacktop = f->stackstart;
      goto L7;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      s[5] = nxco_;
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
      s[5] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(7, BENDER_NATIVE_VM);
  } else {
      uint32_t *nxnpc_ = NULL;
      int nxcont_ = bender_native_call_enter(f, nxcallee_, nxargc_,
                                            d->bytecode + 6, &nxnpc_);
      if (nxcont_ == 1) { NX_CONT(); *pc = nxnpc_; NX_FLUSH(); return BENDER_NATIVE_FRAME; }
      if (nxcont_ == 2) { NX_EXIT(6, BENDER_NATIVE_INTERRUPT); }
      NX_EXIT(6, BENDER_NATIVE_VM);
  } }
L7:;
NX_TICK();
NX_NUM(6,7);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) + (double)(1));
L8:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(8,BENDER_NATIVE_INTERRUPT);
goto L3;
L9:;
NX_TICK();
NX_NUM(2,9);
s[7] = bender_wrap_number(bender_unwrap_number(s[2]) + (double)(1));
L10:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(10); }
f->data[f->stacktop++] = s[5];
f->data[f->stacktop++] = s[7];
f->data[f->stacktop++] = s[4];
L11:;
NX_BOUNDARY(11); /* mktup: VM executes once */
L12:;
NX_BOUNDARY(12);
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
static const BenderNativeCode nx_503_code = {nx_503,nx_503_words,nx_503_constants,nx_503_mask,13,9,4,4,4,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_504_entries, nx_504_edges, nx_504_fallbacks, nx_504_ops, nx_504_vmexits, nx_504_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_504_retired[14];
static BENDER_THREAD_LOCAL uint8_t nx_504_retired_overflow[14];
#endif
static const uint32_t nx_504_words[] = {811,16974884,197662,16974597,4294966556,66594,394270,16844039,33882163,1589,17171717,1283,1323,1283};
static const BenderNativeConstant nx_504_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_504_mask[] = {0x0000000000003fff};
static BenderNativeStep nx_504(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_504_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_504_edges += nxl_edges_; nx_504_fallbacks += nxl_fallbacks_; nx_504_ops += nxl_ops_; nx_504_vmexits += nxl_vmexits_; nx_504_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_504_retired[K] == UINT64_MAX) nx_504_retired_overflow[K] = 1; else nx_504_retired[K]++; } while (0)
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
s[3] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
NX_NUM(3,1);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(1));
L2:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L1;
L5:;
NX_TICK();
NX_NUM(1,5);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[1]) > (double)(0));
L6:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L12;
}
L7:;
NX_TICK();
NX_NUM(1,7);
s[5] = bender_wrap_number(bender_unwrap_number(s[1]) - (double)(1));
L8:;
NX_TICK();
if (f->stacktop + 3 > f->maxstack || f->stacktop + 3 > f->capacity) { NX_BOUNDARY(8); }
f->data[f->stacktop++] = s[0];
f->data[f->stacktop++] = s[5];
f->data[f->stacktop++] = s[2];
L9:;
NX_TICK();
{ Bender nxcallee_ = s[0];
  if (f->stack_overflowed) { NX_EXIT(9, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[6] = nxpred_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(9, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[6] = nxret_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[6] = nxret_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, f->data + f->stackstart);
      s[6] = nxret_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      s[6] = nxco_;
      f->stacktop = f->stackstart;
      goto L10;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 9);
      s = f->data + f->frame;
      s[6] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(10, BENDER_NATIVE_VM);
  } else {
      uint32_t *nxnpc_ = NULL;
      int nxcont_ = bender_native_call_enter(f, nxcallee_, nxargc_,
                                            d->bytecode + 9, &nxnpc_);
      if (nxcont_ == 1) { NX_CONT(); *pc = nxnpc_; NX_FLUSH(); return BENDER_NATIVE_FRAME; }
      if (nxcont_ == 2) { NX_EXIT(9, BENDER_NATIVE_INTERRUPT); }
      NX_EXIT(9, BENDER_NATIVE_VM);
  } }
L10:;
NX_TICK();
NX_NUM(6,10);
s[5] = bender_wrap_number(bender_unwrap_number(s[6]) + (double)(1));
L11:;
NX_BOUNDARY(11);
L12:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(12);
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
static const BenderNativeCode nx_504_code = {nx_504,nx_504_words,nx_504_constants,nx_504_mask,14,7,3,3,3,1625030656,0,1};

