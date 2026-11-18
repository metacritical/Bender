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
static BENDER_THREAD_LOCAL uint64_t nx_1_entries, nx_1_edges, nx_1_fallbacks, nx_1_ops, nx_1_vmexits, nx_1_conts;
#if defined(BENDER_NATIVE_RETIRE_CENSUS) && BENDER_NATIVE_RETIRE_CENSUS
static BENDER_THREAD_LOCAL uint64_t nx_1_retired[11];
static BENDER_THREAD_LOCAL uint8_t nx_1_retired_overflow[11];
#endif
static const uint32_t nx_1_words[] = {811,1067,33752355,460062,50333243,50399035,117835786,134480902,16974597,4294965532,1027};
static const BenderNativeConstant nx_1_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_1_mask[] = {0x00000000000007ff};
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
static const BenderNativeCode nx_1_code = {nx_1,nx_1_words,nx_1_constants,nx_1_mask,11,9,3,3,3,1625030656,0,1};
static Bender cfun_executor_register(int32_t argc, Bender *argv) {
bender_fixarity(argc,2); BenderFunction *f = bender_getfunction(argv,1);
int ok = 0; switch (bender_getinteger(argv,0)) {
case 1: ok = bender_native_register(f, &nx_1_code); break;
default: break; } if (!ok) fprintf(stderr, "native executor registration refused id=%d\n", (int) bender_getinteger(argv,0));
return bender_wrap_boolean(ok); }
static Bender cfun_executor_stats(int32_t argc, Bender *argv) {
bender_fixarity(argc,1); uint64_t a=0,b=0,c=0,d=0,e=0,g=0; switch(bender_getinteger(argv,0)) {
case 1: a=nx_1_entries; b=nx_1_edges; c=nx_1_fallbacks; d=nx_1_ops; e=nx_1_vmexits; g=nx_1_conts; break;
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
        {1,"residency-tuple-dot",nx_1_entries,nx_1_ops,nx_1_vmexits,nx_1_conts},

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
    if (bender_native_registry_count() > 0) {
        fprintf(stderr, "native_init: available 1 frame executors\n");
    } else {
        fprintf(stderr, "native_init: 1 frame executors in this image, but this runtime was built WITHOUT BENDER_NATIVE_EXECUTORS -- the executor tier is inert and every registration will fail\n");
    }
}
Bender native_protected_installer(const char *key) {
 return bender_wrap_nil();
}
