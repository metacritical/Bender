/* AI-authored controlled source-function frame executors. */
#include <bender.h>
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

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_0_entries, nx_0_edges, nx_0_fallbacks, nx_0_ops, nx_0_vmexits, nx_0_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_0_retired[9];
static BENDER_THREAD_LOCAL uint8_t nx_0_retired_overflow[9];
#endif
static const uint32_t nx_0_words[] = {555,811,197667,328734,16975114,84017670,16974597,4294966044,515};
static const BenderNativeConstant nx_0_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_0_mask[] = {0x00000000000001ff};
static BenderNativeStep nx_0(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_0_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_0_edges += nxl_edges_; nx_0_fallbacks += nxl_fallbacks_; nx_0_ops += nxl_ops_; nx_0_vmexits += nxl_vmexits_; nx_0_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_0_retired[K] == UINT64_MAX) nx_0_retired_overflow[K] = 1; else nx_0_retired[K]++; } while (0)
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
static const BenderNativeCode nx_0_code = {nx_0,nx_0_words,nx_0_constants,nx_0_mask,9,6,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[16];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[16];
#endif
static const uint32_t nx_1_words[] = {555,811,197667,787486,197915,1579,395043,395038,100993030,17303818,151126534,17171973,4294965788,16974597,4294964252,515};
static const BenderNativeConstant nx_1_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {0x000000000000ffff};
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
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,16,10,2,2,2,1625030656,0,1};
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
static const uint32_t nx_2_words[] = {555,33555211,1067,263459,722206,263707,50595619,263966,17172490,134349318,796,17172490,134349320,17040389,4294964508,515};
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
static const BenderNativeCode nx_2_code = {nx_2,nx_2_words,nx_2_constants,nx_2_mask,16,9,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_3_retired[12];
static BENDER_THREAD_LOCAL uint8_t nx_3_retired_overflow[12];
#endif
static const uint32_t nx_3_words[] = {555,811,197667,525342,16975109,67115,84281100,17237514,100794886,328475,4294965276,515};
static const BenderNativeConstant nx_3_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_3_mask[] = {0x0000000000000fff};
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
static const BenderNativeCode nx_3_code = {nx_3,nx_3_words,nx_3_constants,nx_3_mask,12,8,2,2,2,1625030656,0,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_4_retired[18];
static BENDER_THREAD_LOCAL uint8_t nx_4_retired_overflow[18];
#endif
static const uint32_t nx_4_words[] = {555,811,197667,918558,197915,1579,395043,526110,394546,2092,526645,17369098,134349318,17171973,4294965276,16974597,4294963740,515};
static const BenderNativeConstant nx_4_constants[] = {
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{BENDER_NIL,0}};
static const uint64_t nx_4_mask[] = {0x00000000000078ff};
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
NX_TICK();
s[8] = d->constants[0]; NX_RETIRE(9);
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
static const BenderNativeCode nx_4_code = {nx_4,nx_4_words,nx_4_constants,nx_4_mask,18,10,2,2,2,1625030656,1,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_5_retired[27];
static BENDER_THREAD_LOCAL uint8_t nx_5_retired_overflow[27];
#endif
static const uint32_t nx_5_words[] = {555,811,197667,1508382,132395,50660874,394508,17106439,1323,329507,919326,133163,84412682,591884,2604,168298760,395570,68140,657461,839387686,133662,16908806,17106181,4294963740,16974597,4294961436,515};
static const BenderNativeConstant nx_5_constants[] = {
{BENDER_NUMBER,1.5000000000000000},
{((BenderType)BENDER_NATIVE_OPAQUE),0},
{BENDER_NIL,0}};
static const uint64_t nx_5_mask[] = {0x0000000000f8c78f};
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
NX_TICK();
s[10] = d->constants[1]; NX_RETIRE(17);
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
static const BenderNativeCode nx_5_code = {nx_5,nx_5_words,nx_5_constants,nx_5_mask,27,11,2,2,2,1625030656,2,1};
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
static BENDER_THREAD_LOCAL uint64_t nx_6_retired[9];
static BENDER_THREAD_LOCAL uint8_t nx_6_retired_overflow[9];
#endif
static const uint32_t nx_6_words[] = {16777813,16909061,50463831,33817867,329301,17172229,67627,117967192,2307};
static const BenderNativeConstant nx_6_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_6_mask[] = {0x00000000000001ff};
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
NX_NUM(0,0);
NX_NUM(1,0);
s[2] = bender_wrap_number(bender_unwrap_number(s[0]) + bender_unwrap_number(s[1]));
L1:;
NX_TICK();
NX_NUM(2,1);
s[3] = bender_wrap_number(bender_unwrap_number(s[2]) + (double)(1));
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(3,2);
s[4] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[3]));
L3:;
NX_TICK();
if (!(bender_native_s4 & 4)) { NX_BOUNDARY(3); }
NX_NUM(4,3);
s[5] = bender_wrap_number(bender_unwrap_number(s[4]) / (double)(2));
L4:;
NX_TICK();
NX_NUM(5,4);
NX_NUM(0,4);
s[6] = bender_wrap_number(bender_unwrap_number(s[5]) + bender_unwrap_number(s[0]));
L5:;
NX_TICK();
NX_NUM(6,5);
s[7] = bender_wrap_number(bender_unwrap_number(s[6]) + (double)(1));
L6:;
NX_TICK();
s[8] = bender_wrap_integer(1); NX_RETIRE(6);
L7:;
NX_TICK();
if (!(bender_native_s4 & 4)) { NX_BOUNDARY(7); }
NX_NUM(8,7);
NX_NUM(7,7);
s[9] = bender_wrap_number(bender_unwrap_number(s[8]) / bender_unwrap_number(s[7]));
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
static const BenderNativeCode nx_6_code = {nx_6,nx_6_words,nx_6_constants,nx_6_mask,9,10,2,2,2,1625030656,0,1};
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

static const struct StudyDescriptor study_descriptors[] = {
{"study-for",0,&nx_0_code},
{"study-nested",1,&nx_1_code},
{"study-branch",2,&nx_2_code},
{"study-div",3,&nx_3_code},
{"study-call",4,&nx_4_code},
{"study-mandel",5,&nx_5_code},
{"study-rational-a",6,&nx_6_code},
{"study-mandel-iter",7,&nx_7_code},
};
static uint64_t study_counter(int id, int which) {
 switch(id) {
case 0: switch(which) {
case 0: return nx_0_entries;
case 1: return nx_0_ops;
case 2: return nx_0_vmexits;
case 3: return nx_0_fallbacks;
case 4: return nx_0_edges;
case 5: return nx_0_conts;
default: return 0;}
case 1: switch(which) {
case 0: return nx_1_entries;
case 1: return nx_1_ops;
case 2: return nx_1_vmexits;
case 3: return nx_1_fallbacks;
case 4: return nx_1_edges;
case 5: return nx_1_conts;
default: return 0;}
case 2: switch(which) {
case 0: return nx_2_entries;
case 1: return nx_2_ops;
case 2: return nx_2_vmexits;
case 3: return nx_2_fallbacks;
case 4: return nx_2_edges;
case 5: return nx_2_conts;
default: return 0;}
case 3: switch(which) {
case 0: return nx_3_entries;
case 1: return nx_3_ops;
case 2: return nx_3_vmexits;
case 3: return nx_3_fallbacks;
case 4: return nx_3_edges;
case 5: return nx_3_conts;
default: return 0;}
case 4: switch(which) {
case 0: return nx_4_entries;
case 1: return nx_4_ops;
case 2: return nx_4_vmexits;
case 3: return nx_4_fallbacks;
case 4: return nx_4_edges;
case 5: return nx_4_conts;
default: return 0;}
case 5: switch(which) {
case 0: return nx_5_entries;
case 1: return nx_5_ops;
case 2: return nx_5_vmexits;
case 3: return nx_5_fallbacks;
case 4: return nx_5_edges;
case 5: return nx_5_conts;
default: return 0;}
case 6: switch(which) {
case 0: return nx_6_entries;
case 1: return nx_6_ops;
case 2: return nx_6_vmexits;
case 3: return nx_6_fallbacks;
case 4: return nx_6_edges;
case 5: return nx_6_conts;
default: return 0;}
case 7: switch(which) {
case 0: return nx_7_entries;
case 1: return nx_7_ops;
case 2: return nx_7_vmexits;
case 3: return nx_7_fallbacks;
case 4: return nx_7_edges;
case 5: return nx_7_conts;
default: return 0;}
default: return 0; }
}
