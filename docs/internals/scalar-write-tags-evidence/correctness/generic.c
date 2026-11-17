#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_310_entries, nx_310_edges, nx_310_fallbacks, nx_310_ops, nx_310_vmexits, nx_310_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_310_retired[14];
static BENDER_THREAD_LOCAL uint8_t nx_310_retired_overflow[14];
#endif
static const uint32_t nx_310_words[] = {555,811,197667,656414,50529572,263454,16975370,100794886,796,16975370,100794888,16974597,4294964764,515};
static const BenderNativeConstant nx_310_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_310_mask[] = {0x0000000000003fff};
static BenderNativeStep nx_310(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_310_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_310_edges += nxl_edges_; nx_310_fallbacks += nxl_fallbacks_; nx_310_ops += nxl_ops_; nx_310_vmexits += nxl_vmexits_; nx_310_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_310_retired[K] == UINT64_MAX) nx_310_retired_overflow[K] = 1; else nx_310_retired[K]++; } while (0)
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
goto L13;
}
L4:;
NX_TICK();
NX_NUM(3,4);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(3));
L5:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L9;
}
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(1,6);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(6,7);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[6]));
L8:;
NX_TICK();
goto L11;
L9:;
NX_TICK();
NX_NUM(3,9);
NX_NUM(1,9);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L10:;
NX_TICK();
NX_NUM(2,10);
NX_NUM(6,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[6]));
L11:;
NX_TICK();
NX_NUM(3,11);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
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
static const BenderNativeCode nx_310_code = {nx_310,nx_310_words,nx_310_constants,nx_310_mask,14,7,2,2,2,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_311_entries, nx_311_edges, nx_311_fallbacks, nx_311_ops, nx_311_vmexits, nx_311_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_311_retired[18];
static BENDER_THREAD_LOCAL uint8_t nx_311_retired_overflow[18];
#endif
static const uint32_t nx_311_words[] = {555,811,1067,197923,787742,50529828,329246,16975626,117703686,50463238,1052,16975626,117703688,50463240,16974597,4294964252,33817862,1283};
static const BenderNativeConstant nx_311_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_311_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_311(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_311_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_311_edges += nxl_edges_; nx_311_fallbacks += nxl_fallbacks_; nx_311_ops += nxl_ops_; nx_311_vmexits += nxl_vmexits_; nx_311_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_311_retired[K] == UINT64_MAX) nx_311_retired_overflow[K] = 1; else nx_311_retired[K]++; } while (0)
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
s[4] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(3,3);
NX_NUM(0,3);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[5])) {
goto L16;
}
L5:;
NX_TICK();
NX_NUM(3,5);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[3]) < (double)(3));
L6:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L11;
}
L7:;
NX_TICK();
NX_NUM(3,7);
NX_NUM(1,7);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L8:;
NX_TICK();
NX_NUM(4,8);
NX_NUM(7,8);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[7]));
L9:;
NX_TICK();
NX_NUM(2,9);
NX_NUM(3,9);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[3]));
L10:;
NX_TICK();
goto L14;
L11:;
NX_TICK();
NX_NUM(3,11);
NX_NUM(1,11);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[1]));
L12:;
NX_TICK();
NX_NUM(4,12);
NX_NUM(7,12);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) - bender_unwrap_number(s[7]));
L13:;
NX_TICK();
NX_NUM(2,13);
NX_NUM(3,13);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[3]));
L14:;
NX_TICK();
NX_NUM(3,14);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L15:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(15,BENDER_NATIVE_INTERRUPT);
goto L3;
L16:;
NX_TICK();
NX_NUM(4,16);
NX_NUM(2,16);
s[5] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[2]));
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
static const BenderNativeCode nx_311_code = {nx_311,nx_311_words,nx_311_constants,nx_311_mask,18,8,2,2,2,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_312_entries, nx_312_edges, nx_312_fallbacks, nx_312_ops, nx_312_vmexits, nx_312_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_312_retired[16];
static BENDER_THREAD_LOCAL uint8_t nx_312_retired_overflow[16];
#endif
static const uint32_t nx_312_words[] = {66331,1067,1323,329251,722462,50661130,460827,33884451,198942,134480902,540,134480904,66331,17106181,4294964508,1027};
static const BenderNativeConstant nx_312_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_312_mask[] = {0x000000000000ffff};
static BenderNativeStep nx_312(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_312_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_312_edges += nxl_edges_; nx_312_fallbacks += nxl_fallbacks_; nx_312_ops += nxl_ops_; nx_312_vmexits += nxl_vmexits_; nx_312_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_312_retired[K] == UINT64_MAX) nx_312_retired_overflow[K] = 1; else nx_312_retired[K]++; } while (0)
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
s[3] = s[1]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(5,3);
NX_NUM(0,3);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L15;
}
L5:;
NX_TICK();
NX_NUM(5,5);
NX_NUM(3,5);
s[7] = bender_wrap_number(bender_unwrap_number(s[5]) * bender_unwrap_number(s[3]));
L6:;
NX_TICK();
s[8] = s[7]; NX_RETIRE(6);
L7:;
NX_TICK();
NX_NUM(5,7);
NX_NUM(2,7);
s[9] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[2]));
L8:;
NX_TICK();
if (!bender_truthy(s[9])) {
goto L11;
}
L9:;
NX_TICK();
NX_NUM(4,9);
NX_NUM(8,9);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[8]));
L10:;
NX_TICK();
goto L12;
L11:;
NX_TICK();
NX_NUM(4,11);
NX_NUM(8,11);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) - bender_unwrap_number(s[8]));
L12:;
NX_TICK();
s[3] = s[1]; NX_RETIRE(12);
L13:;
NX_TICK();
NX_NUM(5,13);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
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
static const BenderNativeCode nx_312_code = {nx_312,nx_312_words,nx_312_constants,nx_312_mask,16,10,3,3,3,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_313_entries, nx_313_edges, nx_313_fallbacks, nx_313_ops, nx_313_vmexits, nx_313_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_313_retired[17];
static BENDER_THREAD_LOCAL uint8_t nx_313_retired_overflow[17];
#endif
static const uint32_t nx_313_words[] = {131867,1067,1323,263715,591390,50595620,263966,17040138,67437830,540,67437832,17040389,4294965020,1572,132638,771,1283};
static const BenderNativeConstant nx_313_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_313_mask[] = {0x0000000000001fff};
static BenderNativeStep nx_313(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_313_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_313_edges += nxl_edges_; nx_313_fallbacks += nxl_fallbacks_; nx_313_ops += nxl_ops_; nx_313_vmexits += nxl_vmexits_; nx_313_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_313_retired[K] == UINT64_MAX) nx_313_retired_overflow[K] = 1; else nx_313_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
s[3] = s[2]; NX_RETIRE(0);
L1:;
NX_TICK();
s[4] = bender_wrap_integer(0); NX_RETIRE(1);
L2:;
NX_TICK();
s[5] = bender_wrap_integer(0); NX_RETIRE(2);
L3:;
NX_TICK();
NX_NUM(4,3);
NX_NUM(0,3);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[0]));
L4:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L13;
}
L5:;
NX_TICK();
NX_NUM(4,5);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[4]) < (double)(3));
L6:;
NX_TICK();
if (!bender_truthy(s[7])) {
goto L10;
}
L7:;
NX_TICK();
NX_NUM(4,7);
NX_NUM(1,7);
s[3] = bender_wrap_number(bender_unwrap_number(s[4]) * bender_unwrap_number(s[1]));
L8:;
NX_TICK();
NX_NUM(5,8);
NX_NUM(4,8);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + bender_unwrap_number(s[4]));
L9:;
NX_TICK();
goto L11;
L10:;
NX_TICK();
NX_NUM(5,10);
NX_NUM(4,10);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) - bender_unwrap_number(s[4]));
L11:;
NX_TICK();
NX_NUM(4,11);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L12:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(12,BENDER_NATIVE_INTERRUPT);
goto L3;
L13:;
NX_TICK();
NX_NUM(0,13);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[0]) < (double)(0));
L14:;
NX_TICK();
if (!bender_truthy(s[6])) {
goto L16;
}
L15:;
NX_BOUNDARY(15);
L16:;
NX_BOUNDARY(16);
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
static const BenderNativeCode nx_313_code = {nx_313,nx_313_words,nx_313_constants,nx_313_mask,17,8,3,3,3,1625030656,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_314_entries, nx_314_edges, nx_314_fallbacks, nx_314_ops, nx_314_vmexits, nx_314_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_314_retired[11];
static BENDER_THREAD_LOCAL uint8_t nx_314_retired_overflow[11];
#endif
static const uint32_t nx_314_words[] = {198691,591902,393498,395035,460570,460571,117638410,84017670,16974597,4294965020,515};
static const BenderNativeConstant nx_314_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_314_mask[] = {0x00000000000007ff};
static BenderNativeStep nx_314(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_314_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_314_edges += nxl_edges_; nx_314_fallbacks += nxl_fallbacks_; nx_314_ops += nxl_ops_; nx_314_vmexits += nxl_vmexits_; nx_314_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_314_retired[K] == UINT64_MAX) nx_314_retired_overflow[K] = 1; else nx_314_retired[K]++; } while (0)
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
NX_NUM(3,0);
NX_NUM(0,0);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L10;
}
L2:;
NX_TICK();
s[6] = s[1]; NX_RETIRE(2);
L3:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(3);
L4:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(4);
L5:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(5);
L6:;
NX_TICK();
NX_NUM(3,6);
NX_NUM(7,6);
s[5] = bender_wrap_number(bender_unwrap_number(s[3]) * bender_unwrap_number(s[7]));
L7:;
NX_TICK();
NX_NUM(2,7);
NX_NUM(5,7);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[5]));
L8:;
NX_TICK();
NX_NUM(3,8);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L9:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(9,BENDER_NATIVE_INTERRUPT);
goto L0;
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
static const BenderNativeCode nx_314_code = {nx_314,nx_314_words,nx_314_constants,nx_314_mask,11,9,2,2,2,0,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_315_entries, nx_315_edges, nx_315_fallbacks, nx_315_ops, nx_315_vmexits, nx_315_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_315_retired[15];
static BENDER_THREAD_LOCAL uint8_t nx_315_retired_overflow[15];
#endif
static const uint32_t nx_315_words[] = {198691,854046,1577,67103,1576,67104,395035,460570,1577,395035,16908806,16974597,198691,4294117405,515};
static const BenderNativeConstant nx_315_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_315_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_315(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_315_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_315_edges += nxl_edges_; nx_315_fallbacks += nxl_fallbacks_; nx_315_ops += nxl_ops_; nx_315_vmexits += nxl_vmexits_; nx_315_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_315_retired[K] == UINT64_MAX) nx_315_retired_overflow[K] = 1; else nx_315_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L14;
}
L2:;
NX_TICK();
s[6] = bender_wrap_true(); NX_RETIRE(2);
L3:;
NX_TICK();
if (bender_checktype(s[6], BENDER_NIL)) {
goto L4;
}
L4:;
NX_TICK();
s[6] = bender_wrap_nil(); NX_RETIRE(4);
L5:;
NX_TICK();
if (!bender_checktype(s[6], BENDER_NIL)) {
goto L6;
}
L6:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(6);
L7:;
NX_TICK();
s[7] = s[7]; NX_RETIRE(7);
L8:;
NX_TICK();
s[6] = bender_wrap_true(); NX_RETIRE(8);
L9:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(9);
L10:;
NX_TICK();
NX_NUM(2,10);
NX_NUM(1,10);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L11:;
NX_TICK();
NX_NUM(3,11);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L12:;
NX_TICK();
NX_NUM(3,12);
NX_NUM(0,12);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L13:;
NX_TICK();
if (bender_truthy(s[8])) {
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(13,BENDER_NATIVE_INTERRUPT);
goto L0;
}
L14:;
NX_BOUNDARY(14);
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
static const BenderNativeCode nx_315_code = {nx_315,nx_315_words,nx_315_constants,nx_315_mask,15,9,2,2,2,0,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_316_entries, nx_316_edges, nx_316_fallbacks, nx_316_ops, nx_316_vmexits, nx_316_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_316_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_316_retired_overflow[6];
#endif
static const uint32_t nx_316_words[] = {197667,263198,16908806,16974597,4294966300,515};
static const BenderNativeConstant nx_316_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_316_mask[] = {0x000000000000003f};
static BenderNativeStep nx_316(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_316_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_316_edges += nxl_edges_; nx_316_fallbacks += nxl_fallbacks_; nx_316_ops += nxl_ops_; nx_316_vmexits += nxl_vmexits_; nx_316_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_316_retired[K] == UINT64_MAX) nx_316_retired_overflow[K] = 1; else nx_316_retired[K]++; } while (0)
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
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) + bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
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
static const BenderNativeCode nx_316_code = {nx_316,nx_316_words,nx_316_constants,nx_316_mask,6,5,2,2,2,0,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_317_entries, nx_317_edges, nx_317_fallbacks, nx_317_ops, nx_317_vmexits, nx_317_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_317_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_317_retired_overflow[6];
#endif
static const uint32_t nx_317_words[] = {197667,263198,16908808,16974597,4294966300,515};
static const BenderNativeConstant nx_317_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_317_mask[] = {0x000000000000003f};
static BenderNativeStep nx_317(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_317_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_317_edges += nxl_edges_; nx_317_fallbacks += nxl_fallbacks_; nx_317_ops += nxl_ops_; nx_317_vmexits += nxl_vmexits_; nx_317_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_317_retired[K] == UINT64_MAX) nx_317_retired_overflow[K] = 1; else nx_317_retired[K]++; } while (0)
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
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) - bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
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
static const BenderNativeCode nx_317_code = {nx_317,nx_317_words,nx_317_constants,nx_317_mask,6,5,2,2,2,0,0,1};
#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_318_entries, nx_318_edges, nx_318_fallbacks, nx_318_ops, nx_318_vmexits, nx_318_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_318_retired[6];
static BENDER_THREAD_LOCAL uint8_t nx_318_retired_overflow[6];
#endif
static const uint32_t nx_318_words[] = {197667,263198,16908810,16974597,4294966300,515};
static const BenderNativeConstant nx_318_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_318_mask[] = {0x000000000000003f};
static BenderNativeStep nx_318(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_318_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_318_edges += nxl_edges_; nx_318_fallbacks += nxl_fallbacks_; nx_318_ops += nxl_ops_; nx_318_vmexits += nxl_vmexits_; nx_318_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_318_retired[K] == UINT64_MAX) nx_318_retired_overflow[K] = 1; else nx_318_retired[K]++; } while (0)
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
NX_NUM(3,0);
NX_NUM(0,0);
s[4] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[4])) {
goto L5;
}
L2:;
NX_TICK();
NX_NUM(2,2);
NX_NUM(1,2);
s[2] = bender_wrap_number(bender_unwrap_number(s[2]) * bender_unwrap_number(s[1]));
L3:;
NX_TICK();
NX_NUM(3,3);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L4:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(4,BENDER_NATIVE_INTERRUPT);
goto L0;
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
static const BenderNativeCode nx_318_code = {nx_318,nx_318_words,nx_318_constants,nx_318_mask,6,5,2,2,2,0,0,1};

#ifdef __FAST_MATH__
#error Native executors require strict floating-point semantics
#endif
#pragma STDC FP_CONTRACT OFF
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC push_options
#pragma GCC optimize ("fp-contract=off")
#endif
static BENDER_THREAD_LOCAL uint64_t nx_319_entries, nx_319_edges, nx_319_fallbacks, nx_319_ops, nx_319_vmexits, nx_319_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_319_retired[7];
static BENDER_THREAD_LOCAL uint8_t nx_319_retired_overflow[7];
#endif
static const uint32_t nx_319_words[] = {198691,329758,1576,395035,16974597,4294966044,1795};
static const BenderNativeConstant nx_319_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_319_mask[] = {0x000000000000007f};
static BenderNativeStep nx_319(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
#ifndef BENDER_NATIVE_TELEMETRY
#define BENDER_NATIVE_TELEMETRY 1
#endif
#if BENDER_NATIVE_TELEMETRY
#define NX_ENTRY() (nx_319_entries++)
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
#define NX_EDGE() (nxl_edges_++)
#define NX_TICK() (nxl_ops_++)
#define NX_FALLBACK() (nxl_fallbacks_++)
#define NX_VMEXIT() (nxl_vmexits_++)
#define NX_CONT() (nxl_conts_++)
#define NX_FLUSH() do { nx_319_edges += nxl_edges_; nx_319_fallbacks += nxl_fallbacks_; nx_319_ops += nxl_ops_; nx_319_vmexits += nxl_vmexits_; nx_319_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0)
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
#define NX_RETIRE(K) do { if (nx_319_retired[K] == UINT64_MAX) nx_319_retired_overflow[K] = 1; else nx_319_retired[K]++; } while (0)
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
default: return BENDER_NATIVE_VM; }
L0:;
NX_TICK();
NX_NUM(3,0);
NX_NUM(0,0);
s[8] = bender_wrap_boolean(bender_unwrap_number(s[3]) < bender_unwrap_number(s[0]));
L1:;
NX_TICK();
if (!bender_truthy(s[8])) {
goto L6;
}
L2:;
NX_TICK();
s[6] = bender_wrap_nil(); NX_RETIRE(2);
L3:;
NX_TICK();
s[7] = s[6]; NX_RETIRE(3);
L4:;
NX_TICK();
NX_NUM(3,4);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + (double)(1));
L5:;
NX_TICK();
NX_EDGE(); if (bender_native_poll(1)) NX_EXIT(5,BENDER_NATIVE_INTERRUPT);
goto L0;
L6:;
NX_BOUNDARY(6);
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
static const BenderNativeCode nx_319_code = {nx_319,nx_319_words,nx_319_constants,nx_319_mask,7,9,2,2,2,0,0,1};
