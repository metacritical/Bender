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
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[9];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[9];
#endif
static const uint32_t nx_1_words[] = {555,811,197667,328734,16975114,84017670,16974597,4294966044,515};
static const BenderNativeConstant nx_1_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {0x00000000000001ff};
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
NX_NUM(0,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L8;
}
L4:;
NX_TICK();
NX_NUM(3,4);
NX_NUM(1,4);
s[5] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L5:;
NX_TICK();
NX_NUM(2,5);
NX_NUM(5,5);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[5]));
L6:;
NX_TICK();
NX_NUM(3,6);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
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
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,9,6,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_2_retired[16];
static BENDER_THREAD_LOCAL uint8_t nx_2_retired_overflow[16];
#endif
static const uint32_t nx_2_words[] = {555,811,197667,787486,197915,1579,395043,395038,100993030,17303818,151126534,17171973,4294965788,16974597,4294964252,515};
static const BenderNativeConstant nx_2_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_2_mask[] = {0x000000000000ffff};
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
NX_NUM(0,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L15;
}
L4:;
NX_TICK();
s[5] = s[3]; NX_RETIRE(4);
L5:;
NX_TICK();
s[6] = bender_wrap_integer(0); NX_RETIRE(5);
L6:;
NX_TICK();
NX_NUM(6,6);
NX_NUM(0,6);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[6]) < bender_unwrap_number(s[0]));
L7:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L13;
}
L8:;
NX_TICK();
NX_NUM(5,8);
NX_NUM(6,8);
s[8] = bender_wrap_number(bender_unwrap_number(s[5]) + bender_unwrap_number(s[6]));
L9:;
NX_TICK();
NX_NUM(8,9);
NX_NUM(1,9);
s[9] = bender_wrap_number(bender_unwrap_number(s[8]) * bender_unwrap_number(s[1]));
L10:;
NX_TICK();
NX_NUM(2,10);
NX_NUM(9,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[9]));
L11:;
NX_TICK();
NX_NUM(6,11);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) + (double)(1));
L12:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(12,BENDER_NATIVE_INTERRUPT);
goto L6;
L13:;
NX_TICK();
NX_NUM(3,13);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L14:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(14,BENDER_NATIVE_INTERRUPT);
goto L2;
L15:;
NX_BOUNDARY(15);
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
static const BenderNativeCode nx_2_code = {nx_2,nx_2_words,nx_2_constants,nx_2_mask,16,10,2,2,2,1625030656,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_3_entries, nx_3_edges, nx_3_fallbacks, nx_3_ops, nx_3_vmexits, nx_3_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_3_retired[16];
static BENDER_THREAD_LOCAL uint8_t nx_3_retired_overflow[16];
#endif
static const uint32_t nx_3_words[] = {555,33555211,1067,263459,722206,263707,50595619,263966,17172490,134349318,796,17172490,134349320,17040389,4294964508,515};
static const BenderNativeConstant nx_3_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_3_mask[] = {0x000000000000ffff};
static BenderNativeStep nx_3(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_3_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_3_edges += nxl_edges_; nx_3_fallbacks += nxl_fallbacks_; nx_3_ops += nxl_ops_; nx_3_vmexits += nxl_vmexits_; nx_3_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_3_retired[K] == UINT64_MAX) nx_3_retired_overflow[K] = 1; else nx_3_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
if (!(bender_native_s4 & 4)) { NX_BOUNDARY(1); }
NX_NUM(0,1);
s[3] = bender_wrap_number(bender_unwrap_number(s[0]) / (double)(2));
L2:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(4,3);
NX_NUM(0,3);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L15;
}
L5:;
NX_TICK();
s[6] = s[4]; NX_RETIRE(5);
L6:;
NX_TICK();
NX_NUM(4,6);
NX_NUM(3,6);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[3]));
L7:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L11;
}
L8:;
NX_TICK();
NX_NUM(6,8);
NX_NUM(1,8);
s[8] = bender_wrap_number(bender_unwrap_number(s[6]) * bender_unwrap_number(s[1]));
L9:;
NX_TICK();
NX_NUM(2,9);
NX_NUM(8,9);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[8]));
L10:;
NX_TICK();
goto L13;
L11:;
NX_TICK();
NX_NUM(6,11);
NX_NUM(1,11);
s[8] = bender_wrap_number(bender_unwrap_number(s[6]) * bender_unwrap_number(s[1]));
L12:;
NX_TICK();
NX_NUM(2,12);
NX_NUM(8,12);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[8]));
L13:;
NX_TICK();
NX_NUM(4,13);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L14:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(14,BENDER_NATIVE_INTERRUPT);
goto L3;
L15:;
NX_BOUNDARY(15);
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
static const BenderNativeCode nx_3_code = {nx_3,nx_3_words,nx_3_constants,nx_3_mask,16,9,2,2,2,1625030656,0,1};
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
static const uint32_t nx_4_words[] = {555,811,197667,525342,16975109,67115,84281100,17237514,100794886,328475,4294965276,515};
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
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
NX_NUM(0,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L11;
}
L4:;
NX_TICK();
NX_NUM(3,4);
s[5] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L5:;
NX_TICK();
s[6] = bender_wrap_integer(1); NX_RETIRE(5);
L6:;
NX_TICK();
if (!(bender_native_s4 & 4)) { NX_BOUNDARY(6); }
NX_NUM(6,6);
NX_NUM(5,6);
s[7] = bender_wrap_number(bender_unwrap_number(s[6]) / bender_unwrap_number(s[5]));
L7:;
NX_TICK();
NX_NUM(7,7);
NX_NUM(1,7);
s[6] = bender_wrap_number(bender_unwrap_number(s[7]) * bender_unwrap_number(s[1]));
L8:;
NX_TICK();
NX_NUM(2,8);
NX_NUM(6,8);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[6]));
L9:;
NX_TICK();
s[3] = s[5]; NX_RETIRE(9);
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
static const BenderNativeCode nx_4_code = {nx_4,nx_4_words,nx_4_constants,nx_4_mask,12,8,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_6_retired[18];
static BENDER_THREAD_LOCAL uint8_t nx_6_retired_overflow[18];
#endif
static const uint32_t nx_6_words[] = {555,811,197667,918558,197915,1579,395043,526110,394546,67110957,526645,17369098,134349318,17171973,4294965276,16974597,4294963740,515};
static const BenderNativeConstant nx_6_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_6_mask[] = {0x00000000000078ff};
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
case 14: goto L14;
case 15: goto L15;
case 16: goto L16;
case 17: goto L17;
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
NX_NUM(0,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L17;
}
L4:;
NX_TICK();
s[5] = s[3]; NX_RETIRE(4);
L5:;
NX_TICK();
s[6] = bender_wrap_integer(0); NX_RETIRE(5);
L6:;
NX_TICK();
NX_NUM(6,6);
NX_NUM(0,6);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[6]) < bender_unwrap_number(s[0]));
L7:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L15;
}
L8:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(8); }
f->data[f->stacktop++] = s[5];
f->data[f->stacktop++] = s[6];
L9:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(9); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 4 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(9); }
s[8] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 4] : nxenv_->as.values[4];
NX_TICK(); NX_RETIRE(9); }
L10:;
NX_TICK();
{ Bender nxcallee_ = s[8];
  if (f->stack_overflowed) { NX_EXIT(10, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[9] = nxpred_;
      f->stacktop = f->stackstart;
      goto L11;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(10, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(10, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(10, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L11;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(10, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L11;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(10, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, f->data + f->stackstart);
      s[9] = nxret_;
      f->stacktop = f->stackstart;
      goto L11;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(10, BENDER_NATIVE_INTERRUPT); }
      s[9] = nxco_;
      f->stacktop = f->stackstart;
      goto L11;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(10, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 10);
      s = f->data + f->frame;
      s[9] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(11, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(10, BENDER_NATIVE_VM);
  } }
L11:;
NX_TICK();
NX_NUM(9,11);
NX_NUM(1,11);
s[8] = bender_wrap_number(bender_unwrap_number(s[9]) * bender_unwrap_number(s[1]));
L12:;
NX_TICK();
NX_NUM(2,12);
NX_NUM(8,12);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[8]));
L13:;
NX_TICK();
NX_NUM(6,13);
s[6] = bender_wrap_number(bender_unwrap_number(s[6]) + (double)(1));
L14:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(14,BENDER_NATIVE_INTERRUPT);
goto L6;
L15:;
NX_TICK();
NX_NUM(3,15);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L16:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(16,BENDER_NATIVE_INTERRUPT);
goto L2;
L17:;
NX_BOUNDARY(17);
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
static const BenderNativeCode nx_6_code = {nx_6,nx_6_words,nx_6_constants,nx_6_mask,18,10,2,2,2,1625030656,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_7_entries, nx_7_edges, nx_7_fallbacks, nx_7_ops, nx_7_vmexits, nx_7_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_7_retired[22];
static BENDER_THREAD_LOCAL uint8_t nx_7_retired_overflow[22];
#endif
static const uint32_t nx_7_words[] = {555,811,1067,839124260,1115422,50529802,33687306,33753098,133419,134810122,17433094,117835784,525062,50530314,33688074,168298758,67700770,133150,796,17040389,4294962972,1027};
static const BenderNativeConstant nx_7_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_7_mask[] = {0x000000000007ffff};
static BenderNativeStep nx_7(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_7_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_7_edges += nxl_edges_; nx_7_fallbacks += nxl_fallbacks_; nx_7_ops += nxl_ops_; nx_7_vmexits += nxl_vmexits_; nx_7_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_7_retired[K] == UINT64_MAX) nx_7_retired_overflow[K] = 1; else nx_7_retired[K]++; } while (0)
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
NX_TICK();
NX_NUM(4,3);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[4]) < (double)(50));
L4:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L21;
}
L5:;
NX_TICK();
NX_NUM(3,5);
NX_NUM(3,5);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[3]));
L6:;
NX_TICK();
NX_NUM(2,6);
NX_NUM(2,6);
s[7] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[2]));
L7:;
NX_TICK();
NX_NUM(3,7);
NX_NUM(2,7);
s[8] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[2]));
L8:;
NX_TICK();
s[9] = bender_wrap_integer(2); NX_RETIRE(8);
L9:;
NX_TICK();
NX_NUM(9,9);
NX_NUM(8,9);
s[10] = bender_wrap_number(bender_unwrap_number(s[9]) * bender_unwrap_number(s[8]));
L10:;
NX_TICK();
NX_NUM(10,10);
NX_NUM(1,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[10]) + bender_unwrap_number(s[1]));
L11:;
NX_TICK();
NX_NUM(6,11);
NX_NUM(7,11);
s[8] = bender_wrap_number(bender_unwrap_number(s[6]) - bender_unwrap_number(s[7]));
L12:;
NX_TICK();
NX_NUM(8,12);
NX_NUM(0,12);
s[3] = bender_wrap_number(bender_unwrap_number(s[8]) + bender_unwrap_number(s[0]));
L13:;
NX_TICK();
NX_NUM(3,13);
NX_NUM(3,13);
s[8] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[3]));
L14:;
NX_TICK();
NX_NUM(2,14);
NX_NUM(2,14);
s[10] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[2]));
L15:;
NX_TICK();
NX_NUM(8,15);
NX_NUM(10,15);
s[9] = bender_wrap_number(bender_unwrap_number(s[8]) + bender_unwrap_number(s[10]));
L16:;
NX_TICK();
NX_NUM(9,16);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[9]) > (double)(4));
L17:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L19;
}
L18:;
NX_TICK();
goto L21;
L19:;
NX_TICK();
NX_NUM(4,19);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L20:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(20,BENDER_NATIVE_INTERRUPT);
goto L3;
L21:;
NX_BOUNDARY(21);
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
static const BenderNativeCode nx_7_code = {nx_7,nx_7_words,nx_7_constants,nx_7_mask,22,11,2,2,2,1625030656,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_8_entries, nx_8_edges, nx_8_fallbacks, nx_8_ops, nx_8_vmexits, nx_8_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_8_retired[27];
static BENDER_THREAD_LOCAL uint8_t nx_8_retired_overflow[27];
#endif
static const uint32_t nx_8_words[] = {555,811,197667,1508382,132395,50660874,394508,17106439,1323,329507,919326,133163,84412682,591884,2604,168298760,395570,100665901,657461,839387686,133662,16908806,17106181,4294963740,16974597,4294961436,515};
static const BenderNativeConstant nx_8_constants[] = {
{BENDER_NUMBER,1.5000000000000000},
{BENDER_NIL,0}};
static const uint64_t nx_8_mask[] = {0x0000000000f8c78f};
static BenderNativeStep nx_8(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_8_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_8_edges += nxl_edges_; nx_8_fallbacks += nxl_fallbacks_; nx_8_ops += nxl_ops_; nx_8_vmexits += nxl_vmexits_; nx_8_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_8_retired[K] == UINT64_MAX) nx_8_retired_overflow[K] = 1; else nx_8_retired[K]++; } while (0)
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
NX_TICK();
s[2] = bender_wrap_integer(0); NX_RETIRE(0);
L1:;
NX_TICK();
s[3] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
NX_NUM(3,2);
NX_NUM(0,2);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L3:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L26;
}
L4:;
NX_TICK();
s[5] = bender_wrap_integer(2); NX_RETIRE(4);
L5:;
NX_TICK();
NX_NUM(5,5);
NX_NUM(3,5);
s[6] = bender_wrap_number(bender_unwrap_number(s[5]) * bender_unwrap_number(s[3]));
L6:;
NX_TICK();
if (!(bender_native_s4 & 4)) { NX_BOUNDARY(6); }
NX_NUM(6,6);
NX_NUM(0,6);
s[5] = bender_wrap_number(bender_unwrap_number(s[6]) / bender_unwrap_number(s[0]));
L7:;
NX_TICK();
NX_NUM(5,7);
s[6] = bender_wrap_number(bender_unwrap_number(s[5]) - (double)(1));
L8:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(8);
L9:;
NX_TICK();
NX_NUM(5,9);
NX_NUM(0,9);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[0]));
L10:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L24;
}
L11:;
NX_TICK();
s[8] = bender_wrap_integer(2); NX_RETIRE(11);
L12:;
NX_TICK();
NX_NUM(8,12);
NX_NUM(5,12);
s[9] = bender_wrap_number(bender_unwrap_number(s[8]) * bender_unwrap_number(s[5]));
L13:;
NX_TICK();
if (!(bender_native_s4 & 4)) { NX_BOUNDARY(13); }
NX_NUM(9,13);
NX_NUM(0,13);
s[8] = bender_wrap_number(bender_unwrap_number(s[9]) / bender_unwrap_number(s[0]));
L14:;
NX_TICK();
s[10] = d->constants[0]; NX_RETIRE(14);
L15:;
NX_TICK();
NX_NUM(8,15);
NX_NUM(10,15);
s[9] = bender_wrap_number(bender_unwrap_number(s[8]) - bender_unwrap_number(s[10]));
L16:;
NX_TICK();
if (f->stacktop + 2 > f->maxstack || f->stacktop + 2 > f->capacity) { NX_BOUNDARY(16); }
f->data[f->stacktop++] = s[9];
f->data[f->stacktop++] = s[6];
L17:;
{ BenderFunction *nxfn_ = ((BenderStackFrame *)(s - BENDER_FRAME_SIZE))->func;
if (!nxfn_ || nxfn_->def != d || d->environments_length <= 0) { NX_BOUNDARY(17); }
BenderFuncEnv *nxenv_ = nxfn_->envs[0];
if (!nxenv_ || nxenv_->length <= 6 || !bender_env_valid(nxenv_)) { NX_BOUNDARY(17); }
s[10] = nxenv_->offset > 0 ? nxenv_->as.fiber->data[nxenv_->offset + 6] : nxenv_->as.values[6];
NX_TICK(); NX_RETIRE(17); }
L18:;
NX_TICK();
{ Bender nxcallee_ = s[10];
  if (f->stack_overflowed) { NX_EXIT(18, BENDER_NATIVE_VM); }
  int32_t nxargc_ = f->stacktop - f->stackstart;
  BenderCFunction nxfn_ = NULL;
  switch (bender_type(nxcallee_)) {
  case BENDER_FUNCTION: {
    Bender nxpred_;
    int nxpk_ = bender_native_core_predicate_polled(nxcallee_, nxargc_, f->data + f->stackstart, &nxpred_);
    if (nxpk_ == BENDER_NATIVE_PREDICATE_HIT) {
      s[8] = nxpred_;
      f->stacktop = f->stackstart;
      goto L19;
    }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_INTERRUPT) { NX_EXIT(18, BENDER_NATIVE_INTERRUPT); }
    if (nxpk_ == BENDER_NATIVE_PREDICATE_VM) { NX_EXIT(18, BENDER_NATIVE_VM); }
    nxfn_ = bender_native_alias_cfun(nxcallee_, nxargc_);
    if (nxfn_) {
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(nxfn_, nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(18, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (nxfn_)(nxargc_, f->data + f->stackstart);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L19;
    }
    }
    break; }
  case BENDER_CFUNCTION: {
    const uint8_t *nxbytes_ = NULL; int32_t nxlen_ = 0;
    if (bender_native_buffer_push_string_ready(nxcallee_, nxargc_, f->data + f->stackstart, &nxbytes_, &nxlen_)) {
      if (bender_native_poll(1)) { NX_EXIT(18, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = bender_native_buffer_push_string_commit(nxargc_, f->data + f->stackstart, nxbytes_, nxlen_);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L19;
    }
    if ((bender_native_s4 & 4) && nx_s4_pure_cfun(bender_unwrap_cfunction(nxcallee_), nxargc_, f->data + f->stackstart)) {
      if (bender_native_poll(1)) { NX_EXIT(18, BENDER_NATIVE_INTERRUPT); }
      Bender nxret_ = (bender_unwrap_cfunction(nxcallee_))(nxargc_, f->data + f->stackstart);
      s[8] = nxret_;
      f->stacktop = f->stackstart;
      goto L19;
    }
    break; }
  case BENDER_TABLE: case BENDER_STRUCT: case BENDER_ARRAY: case BENDER_TUPLE:
  case BENDER_STRING: case BENDER_SYMBOL: case BENDER_KEYWORD: case BENDER_BUFFER: {
    Bender nxco_;
    if (bender_native_container_call_fast(nxcallee_, nxargc_, f->data + f->stackstart, &nxco_)) {
      if (bender_native_poll(1)) { NX_EXIT(18, BENDER_NATIVE_INTERRUPT); }
      s[8] = nxco_;
      f->stacktop = f->stackstart;
      goto L19;
    }
    break; }
  default: break;
  }
  if (nxfn_) {
      /* Only the direct-wrapper path polls here. Ordinary
         JOP_CALL polls after fallback; never poll twice. */
      if (bender_native_poll(1)) { NX_EXIT(18, BENDER_NATIVE_INTERRUPT); }
      NX_FLUSH();
      Bender nxret_ = bender_native_alias_call(f, nxfn_, nxargc_, d->bytecode + 18);
      s = f->data + f->frame;
      s[8] = nxret_;
      bender_native_alias_after_call();
      NX_VMEXIT(); NX_EXIT(19, BENDER_NATIVE_VM);
  } else {
      NX_EXIT(18, BENDER_NATIVE_VM);
  } }
L19:;
NX_TICK();
NX_NUM(8,19);
s[10] = bender_wrap_boolean(bender_unwrap_number(s[8]) == (double)(50));
L20:;
NX_TICK();
if (!bender_truthy(s[10])) {
goto L22;
}
L21:;
NX_TICK();
NX_NUM(2,21);
NX_NUM(1,21);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L22:;
NX_TICK();
NX_NUM(5,22);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L23:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(23,BENDER_NATIVE_INTERRUPT);
goto L9;
L24:;
NX_TICK();
NX_NUM(3,24);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L25:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(25,BENDER_NATIVE_INTERRUPT);
goto L2;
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
static const BenderNativeCode nx_8_code = {nx_8,nx_8_words,nx_8_constants,nx_8_mask,27,11,2,2,2,1625030656,1,1};
static Bender cfun_executor_register(int32_t argc, Bender *argv) {
bender_fixarity(argc,2); BenderFunction *f = bender_getfunction(argv,1);
int ok = 0; switch (bender_getinteger(argv,0)) {
case 1: ok = bender_native_register(f, &nx_1_code); break;
case 2: ok = bender_native_register(f, &nx_2_code); break;
case 3: ok = bender_native_register(f, &nx_3_code); break;
case 4: ok = bender_native_register(f, &nx_4_code); break;
case 6: ok = bender_native_register(f, &nx_6_code); break;
case 7: ok = bender_native_register(f, &nx_7_code); break;
case 8: ok = bender_native_register(f, &nx_8_code); break;
default: break; } if (!ok) fprintf(stderr, "native executor registration refused id=%d\n", (int) bender_getinteger(argv,0));
return bender_wrap_boolean(ok); }
static Bender cfun_executor_stats(int32_t argc, Bender *argv) {
bender_fixarity(argc,1); uint64_t a=0,b=0,c=0,d=0,e=0,g=0; switch(bender_getinteger(argv,0)) {
case 1: a=nx_1_entries; b=nx_1_edges; c=nx_1_fallbacks; d=nx_1_ops; e=nx_1_vmexits; g=nx_1_conts; break;
case 2: a=nx_2_entries; b=nx_2_edges; c=nx_2_fallbacks; d=nx_2_ops; e=nx_2_vmexits; g=nx_2_conts; break;
case 3: a=nx_3_entries; b=nx_3_edges; c=nx_3_fallbacks; d=nx_3_ops; e=nx_3_vmexits; g=nx_3_conts; break;
case 4: a=nx_4_entries; b=nx_4_edges; c=nx_4_fallbacks; d=nx_4_ops; e=nx_4_vmexits; g=nx_4_conts; break;
case 6: a=nx_6_entries; b=nx_6_edges; c=nx_6_fallbacks; d=nx_6_ops; e=nx_6_vmexits; g=nx_6_conts; break;
case 7: a=nx_7_entries; b=nx_7_edges; c=nx_7_fallbacks; d=nx_7_ops; e=nx_7_vmexits; g=nx_7_conts; break;
case 8: a=nx_8_entries; b=nx_8_edges; c=nx_8_fallbacks; d=nx_8_ops; e=nx_8_vmexits; g=nx_8_conts; break;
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


double study_rational_a(double p0, double p1) {
    double s2;
    double s3;
    double s4;
    double s5;
    double s6;
    double s7;
    uint64_t s8;
    double s9;
    s2 = p0 + p1;
    s3 = s2 + 1;
    s4 = s2 * s3;
    s5 = s4 / 2;
    s6 = s5 + p0;
    s7 = s6 + 1;
    s8 = 1;
    s9 = (double)(s8) / s7;
    return s9;
}
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
static BENDER_THREAD_LOCAL unsigned long long study_rational_a_telemetry_calls;
static BENDER_THREAD_LOCAL unsigned long long study_rational_a_telemetry_arity_failures;
static BENDER_THREAD_LOCAL unsigned long long study_rational_a_telemetry_type_failures;
static void study_rational_a_telemetry_report(void) {
  if (study_rational_a_telemetry_calls || study_rational_a_telemetry_arity_failures || study_rational_a_telemetry_type_failures)
    fprintf(stderr, "native-telemetry id=00000005 name=study_rational_a calls=%llu arity-guard-failures=%llu type-guard-failures=%llu\n", study_rational_a_telemetry_calls, study_rational_a_telemetry_arity_failures, study_rational_a_telemetry_type_failures);
}
#define study_rational_a_TELEMETRY_HIT() (++study_rational_a_telemetry_calls)
#define study_rational_a_TELEMETRY_ARITY_GUARD() (++study_rational_a_telemetry_arity_failures)
#define study_rational_a_TELEMETRY_TYPE_GUARD() (++study_rational_a_telemetry_type_failures)
#else
#define study_rational_a_TELEMETRY_HIT() ((void)0)
#define study_rational_a_TELEMETRY_ARITY_GUARD() ((void)0)
#define study_rational_a_TELEMETRY_TYPE_GUARD() ((void)0)
#define study_rational_a_telemetry_report() ((void)0)
#endif
static Bender study_rational_a_wrapper(int32_t argc, Bender *argv) {
    if (argc != 2) { study_rational_a_TELEMETRY_ARITY_GUARD(); bender_panicf("native study_rational_a called with %d arguments, expected 2", argc); }
    if (bender_type(argv[0]) != BENDER_NUMBER) { study_rational_a_TELEMETRY_TYPE_GUARD(); bender_panicf("native study_rational_a argument 0 has wrong Bender type"); }
    if (bender_type(argv[1]) != BENDER_NUMBER) { study_rational_a_TELEMETRY_TYPE_GUARD(); bender_panicf("native study_rational_a argument 1 has wrong Bender type"); }
    study_rational_a_TELEMETRY_HIT();
    return bender_wrap_number(study_rational_a(bender_unwrap_number(argv[0]), bender_unwrap_number(argv[1])));
}
#undef study_rational_a_TELEMETRY_HIT
#undef study_rational_a_TELEMETRY_ARITY_GUARD
#undef study_rational_a_TELEMETRY_TYPE_GUARD

/* AI-authored (S1-b) inline bodies, after the linked wrappers they may call. */
/* AI-authored (S4b) pure C function calls from executors (tools/native-spec-cfun.ben). */
#if defined(__GNUC__) || defined(__clang__)
__attribute__((unused))
#endif
static int nx_s4_pure_cfun(BenderCFunction cf, int32_t argc, const Bender *argv) {
    int32_t n;
    if (cf == study_rational_a_wrapper) n = 2;
    else if (0 == (n = bender_native_pure_math_cfun(cf))) return 0;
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
        {1,"study-for",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},
{2,"study-nested",nx_2_entries,nx_2_ops,nx_2_vmexits,nx_2_conts},
{3,"study-branch",nx_3_entries,nx_3_ops,nx_3_vmexits,nx_3_conts},
{4,"study-div",nx_4_entries,nx_4_ops,nx_4_vmexits,nx_4_conts},
{6,"study-call",nx_6_entries,nx_6_ops,nx_6_vmexits,nx_6_conts},
{7,"study-mandel-iter",nx_7_entries,nx_7_ops,nx_7_vmexits,nx_7_conts},
{8,"study-mandel",nx_8_entries,nx_8_ops,nx_8_vmexits,nx_8_conts},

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
    study_rational_a_telemetry_report();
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
    { "study-rational-a", study_rational_a_wrapper, NULL },
    { NULL, NULL, NULL } };
    bender_cfuns(env, "native", regs);
    bender_native_register_predicates(env);
    bender_native_registry_add(&nx_1_code);
    bender_native_registry_add(&nx_2_code);
    bender_native_registry_add(&nx_3_code);
    bender_native_registry_add(&nx_4_code);
    bender_native_registry_add(&nx_6_code);
    bender_native_registry_add(&nx_7_code);
    bender_native_registry_add(&nx_8_code);
    fprintf(stderr, "native_init: registered 1 wrappers\n");
    if (bender_native_registry_count() > 0) {
        fprintf(stderr, "native_init: available 7 frame executors\n");
    } else {
        fprintf(stderr, "native_init: 7 frame executors in this image, but this runtime was built WITHOUT BENDER_NATIVE_EXECUTORS -- the executor tier is inert and every registration will fail\n");
    }
}
Bender native_protected_installer(const char *key) {
 return bender_wrap_nil();
}
