 typedef float float_t;
    typedef double double_t;
extern int __math_errhandling(void);
extern int __fpclassifyf(float);
extern int __fpclassifyd(double);
extern int __fpclassifyl(long double);
inline __attribute__ ((__always_inline__)) int __inline_isfinitef(float);
inline __attribute__ ((__always_inline__)) int __inline_isfinited(double);
inline __attribute__ ((__always_inline__)) int __inline_isfinitel(long double);
inline __attribute__ ((__always_inline__)) int __inline_isinff(float);
inline __attribute__ ((__always_inline__)) int __inline_isinfd(double);
inline __attribute__ ((__always_inline__)) int __inline_isinfl(long double);
inline __attribute__ ((__always_inline__)) int __inline_isnanf(float);
inline __attribute__ ((__always_inline__)) int __inline_isnand(double);
inline __attribute__ ((__always_inline__)) int __inline_isnanl(long double);
inline __attribute__ ((__always_inline__)) int __inline_isnormalf(float);
inline __attribute__ ((__always_inline__)) int __inline_isnormald(double);
inline __attribute__ ((__always_inline__)) int __inline_isnormall(long double);
inline __attribute__ ((__always_inline__)) int __inline_signbitf(float);
inline __attribute__ ((__always_inline__)) int __inline_signbitd(double);
inline __attribute__ ((__always_inline__)) int __inline_signbitl(long double);
inline __attribute__ ((__always_inline__)) int __inline_isfinitef(float __x) {
    return __x == __x && __builtin_fabsf(__x) != __builtin_inff();
}
inline __attribute__ ((__always_inline__)) int __inline_isfinited(double __x) {
    return __x == __x && __builtin_fabs(__x) != __builtin_inf();
}
inline __attribute__ ((__always_inline__)) int __inline_isfinitel(long double __x) {
    return __x == __x && __builtin_fabsl(__x) != __builtin_infl();
}
inline __attribute__ ((__always_inline__)) int __inline_isinff(float __x) {
    return __builtin_fabsf(__x) == __builtin_inff();
}
inline __attribute__ ((__always_inline__)) int __inline_isinfd(double __x) {
    return __builtin_fabs(__x) == __builtin_inf();
}
inline __attribute__ ((__always_inline__)) int __inline_isinfl(long double __x) {
    return __builtin_fabsl(__x) == __builtin_infl();
}
inline __attribute__ ((__always_inline__)) int __inline_isnanf(float __x) {
    return __x != __x;
}
inline __attribute__ ((__always_inline__)) int __inline_isnand(double __x) {
    return __x != __x;
}
inline __attribute__ ((__always_inline__)) int __inline_isnanl(long double __x) {
    return __x != __x;
}
inline __attribute__ ((__always_inline__)) int __inline_signbitf(float __x) {
    union { float __f; unsigned int __u; } __u;
    __u.__f = __x;
    return (int)(__u.__u >> 31);
}
inline __attribute__ ((__always_inline__)) int __inline_signbitd(double __x) {
    union { double __f; unsigned long long __u; } __u;
    __u.__f = __x;
    return (int)(__u.__u >> 63);
}
inline __attribute__ ((__always_inline__)) int __inline_signbitl(long double __x) {
    union { long double __f; unsigned long long __u;} __u;
    __u.__f = __x;
    return (int)(__u.__u >> 63);
}
inline __attribute__ ((__always_inline__)) int __inline_isnormalf(float __x) {
    return __inline_isfinitef(__x) && __builtin_fabsf(__x) >= 1.17549435e-38F;
}
inline __attribute__ ((__always_inline__)) int __inline_isnormald(double __x) {
    return __inline_isfinited(__x) && __builtin_fabs(__x) >= 2.2250738585072014e-308;
}
inline __attribute__ ((__always_inline__)) int __inline_isnormall(long double __x) {
    return __inline_isfinitel(__x) && __builtin_fabsl(__x) >= 2.2250738585072014e-308L;
}
extern float acosf(float);
extern double acos(double);
extern long double acosl(long double);
extern float asinf(float);
extern double asin(double);
extern long double asinl(long double);
extern float atanf(float);
extern double atan(double);
extern long double atanl(long double);
extern float atan2f(float, float);
extern double atan2(double, double);
extern long double atan2l(long double, long double);
extern float cosf(float);
extern double cos(double);
extern long double cosl(long double);
extern float sinf(float);
extern double sin(double);
extern long double sinl(long double);
extern float tanf(float);
extern double tan(double);
extern long double tanl(long double);
extern float acoshf(float);
extern double acosh(double);
extern long double acoshl(long double);
extern float asinhf(float);
extern double asinh(double);
extern long double asinhl(long double);
extern float atanhf(float);
extern double atanh(double);
extern long double atanhl(long double);
extern float coshf(float);
extern double cosh(double);
extern long double coshl(long double);
extern float sinhf(float);
extern double sinh(double);
extern long double sinhl(long double);
extern float tanhf(float);
extern double tanh(double);
extern long double tanhl(long double);
extern float expf(float);
extern double exp(double);
extern long double expl(long double);
extern float exp2f(float);
extern double exp2(double);
extern long double exp2l(long double);
extern float expm1f(float);
extern double expm1(double);
extern long double expm1l(long double);
extern float logf(float);
extern double log(double);
extern long double logl(long double);
extern float log10f(float);
extern double log10(double);
extern long double log10l(long double);
extern float log2f(float);
extern double log2(double);
extern long double log2l(long double);
extern float log1pf(float);
extern double log1p(double);
extern long double log1pl(long double);
extern float logbf(float);
extern double logb(double);
extern long double logbl(long double);
extern float modff(float, float *);
extern double modf(double, double *);
extern long double modfl(long double, long double *);
extern float ldexpf(float, int);
extern double ldexp(double, int);
extern long double ldexpl(long double, int);
extern float frexpf(float, int *);
extern double frexp(double, int *);
extern long double frexpl(long double, int *);
extern int ilogbf(float);
extern int ilogb(double);
extern int ilogbl(long double);
extern float scalbnf(float, int);
extern double scalbn(double, int);
extern long double scalbnl(long double, int);
extern float scalblnf(float, long int);
extern double scalbln(double, long int);
extern long double scalblnl(long double, long int);
extern float fabsf(float);
extern double fabs(double);
extern long double fabsl(long double);
extern float cbrtf(float);
extern double cbrt(double);
extern long double cbrtl(long double);
extern float hypotf(float, float);
extern double hypot(double, double);
extern long double hypotl(long double, long double);
extern float powf(float, float);
extern double pow(double, double);
extern long double powl(long double, long double);
extern float sqrtf(float);
extern double sqrt(double);
extern long double sqrtl(long double);
extern float erff(float);
extern double erf(double);
extern long double erfl(long double);
extern float erfcf(float);
extern double erfc(double);
extern long double erfcl(long double);
extern float lgammaf(float);
extern double lgamma(double);
extern long double lgammal(long double);
extern float tgammaf(float);
extern double tgamma(double);
extern long double tgammal(long double);
extern float ceilf(float);
extern double ceil(double);
extern long double ceill(long double);
extern float floorf(float);
extern double floor(double);
extern long double floorl(long double);
extern float nearbyintf(float);
extern double nearbyint(double);
extern long double nearbyintl(long double);
extern float rintf(float);
extern double rint(double);
extern long double rintl(long double);
extern long int lrintf(float);
extern long int lrint(double);
extern long int lrintl(long double);
extern float roundf(float);
extern double round(double);
extern long double roundl(long double);
extern long int lroundf(float);
extern long int lround(double);
extern long int lroundl(long double);
extern long long int llrintf(float);
extern long long int llrint(double);
extern long long int llrintl(long double);
extern long long int llroundf(float);
extern long long int llround(double);
extern long long int llroundl(long double);
extern float truncf(float);
extern double trunc(double);
extern long double truncl(long double);
extern float fmodf(float, float);
extern double fmod(double, double);
extern long double fmodl(long double, long double);
extern float remainderf(float, float);
extern double remainder(double, double);
extern long double remainderl(long double, long double);
extern float remquof(float, float, int *);
extern double remquo(double, double, int *);
extern long double remquol(long double, long double, int *);
extern float copysignf(float, float);
extern double copysign(double, double);
extern long double copysignl(long double, long double);
extern float nanf(const char *);
extern double nan(const char *);
extern long double nanl(const char *);
extern float nextafterf(float, float);
extern double nextafter(double, double);
extern long double nextafterl(long double, long double);
extern double nexttoward(double, long double);
extern float nexttowardf(float, long double);
extern long double nexttowardl(long double, long double);
extern float fdimf(float, float);
extern double fdim(double, double);
extern long double fdiml(long double, long double);
extern float fmaxf(float, float);
extern double fmax(double, double);
extern long double fmaxl(long double, long double);
extern float fminf(float, float);
extern double fmin(double, double);
extern long double fminl(long double, long double);
extern float fmaf(float, float, float);
extern double fma(double, double, double);
extern long double fmal(long double, long double, long double);
extern float __exp10f(float) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
extern double __exp10(double) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
inline __attribute__ ((__always_inline__)) void __sincosf(float __x, float *__sinp, float *__cosp);
inline __attribute__ ((__always_inline__)) void __sincos(double __x, double *__sinp, double *__cosp);
extern float __cospif(float) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
extern double __cospi(double) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
extern float __sinpif(float) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
extern double __sinpi(double) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
extern float __tanpif(float) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
extern double __tanpi(double) __attribute__((availability(macos,introduced=10.9))) __attribute__((availability(ios,introduced=7.0)));
extern _Float16 __fabsf16(_Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __hypotf16(_Float16, _Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __sqrtf16(_Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __ceilf16(_Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __floorf16(_Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __rintf16(_Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __roundf16(_Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __truncf16(_Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __copysignf16(_Float16, _Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __nextafterf16(_Float16, _Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __fmaxf16(_Float16, _Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __fminf16(_Float16, _Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
extern _Float16 __fmaf16(_Float16, _Float16, _Float16) __attribute__((availability(macos,introduced=15.0))) __attribute__((availability(ios,introduced=18.0))) __attribute__((availability(watchos,introduced=11.0))) __attribute__((availability(tvos,introduced=18.0)));
inline __attribute__ ((__always_inline__)) void __sincospif(float __x, float *__sinp, float *__cosp);
inline __attribute__ ((__always_inline__)) void __sincospi(double __x, double *__sinp, double *__cosp);
struct __float2 { float __sinval; float __cosval; };
struct __double2 { double __sinval; double __cosval; };
extern struct __float2 __sincosf_stret(float);
extern struct __double2 __sincos_stret(double);
extern struct __float2 __sincospif_stret(float);
extern struct __double2 __sincospi_stret(double);
inline __attribute__ ((__always_inline__)) void __sincosf(float __x, float *__sinp, float *__cosp) {
    const struct __float2 __stret = __sincosf_stret(__x);
    *__sinp = __stret.__sinval; *__cosp = __stret.__cosval;
}
inline __attribute__ ((__always_inline__)) void __sincos(double __x, double *__sinp, double *__cosp) {
    const struct __double2 __stret = __sincos_stret(__x);
    *__sinp = __stret.__sinval; *__cosp = __stret.__cosval;
}
inline __attribute__ ((__always_inline__)) void __sincospif(float __x, float *__sinp, float *__cosp) {
    const struct __float2 __stret = __sincospif_stret(__x);
    *__sinp = __stret.__sinval; *__cosp = __stret.__cosval;
}
inline __attribute__ ((__always_inline__)) void __sincospi(double __x, double *__sinp, double *__cosp) {
    const struct __double2 __stret = __sincospi_stret(__x);
    *__sinp = __stret.__sinval; *__cosp = __stret.__cosval;
}
extern double j0(double) __attribute__((availability(macos,introduced=10.0))) __attribute__((availability(ios,introduced=3.2)));
extern double j1(double) __attribute__((availability(macos,introduced=10.0))) __attribute__((availability(ios,introduced=3.2)));
extern double jn(int, double) __attribute__((availability(macos,introduced=10.0))) __attribute__((availability(ios,introduced=3.2)));
extern double y0(double) __attribute__((availability(macos,introduced=10.0))) __attribute__((availability(ios,introduced=3.2)));
extern double y1(double) __attribute__((availability(macos,introduced=10.0))) __attribute__((availability(ios,introduced=3.2)));
extern double yn(int, double) __attribute__((availability(macos,introduced=10.0))) __attribute__((availability(ios,introduced=3.2)));
extern double scalb(double, double);
extern int signgam;
struct exception {
    int type;
    char *name;
    double arg1;
    double arg2;
    double retval;
};
#pragma STDC FP_CONTRACT OFF
static BENDER_THREAD_LOCAL uint64_t nx_800_entries, nx_800_edges, nx_800_fallbacks, nx_800_ops, nx_800_vmexits, nx_800_conts;
static const uint32_t nx_800_words[] = {66331,1067,263459,394526,17040901,33949450,117637894,394267,4294965788,16975137,197918,33752582,1539,33752584,1539};
static const BenderNativeConstant nx_800_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_800_mask[] = {0x0000000000007fff};
static BenderNativeStep nx_800(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
(nx_800_entries++);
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
(nxl_ops_++);
s[3] = s[1]; ((void)0);
L1:;
(nxl_ops_++);
s[4] = bender_wrap_integer(0); ((void)0);
L2:;
{
double nxsl_n_[8] = {0};
int nxsl_b_[8] = {0};
int nxsl_tag_[8] = {0};
int nxsl_dirty_[8] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h2_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h2_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h2_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h2_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!( sizeof(nxsl_n_[0]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[0])) : sizeof(nxsl_n_[0]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[0])) : __inline_isfinitel((long double)(nxsl_n_[0])))) { (nxl_fallbacks_++); goto nxsl_h2_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!( sizeof(nxsl_n_[2]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[2])) : sizeof(nxsl_n_[2]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[2])) : __inline_isfinitel((long double)(nxsl_n_[2])))) { (nxl_fallbacks_++); goto nxsl_h2_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!( sizeof(nxsl_n_[3]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[3])) : sizeof(nxsl_n_[3]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[3])) : __inline_isfinitel((long double)(nxsl_n_[3])))) { (nxl_fallbacks_++); goto nxsl_h2_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!( sizeof(nxsl_n_[4]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[4])) : sizeof(nxsl_n_[4]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[4])) : __inline_isfinitel((long double)(nxsl_n_[4])))) { (nxl_fallbacks_++); goto nxsl_h2_generic_; }
nxsl_tag_[4] = 1;
goto nxsl_h2_p2_;
nxsl_h2_p2_: {
nxsl_b_[5] = nxsl_n_[4] < nxsl_n_[0];
nxsl_tag_[5] = 2;
nxsl_dirty_[5] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h2_p3_;
}
nxsl_h2_p3_: {
(nxl_ops_++);
if (!(nxsl_b_[5])) {
((void)0);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L9;
}
((void)0);
goto nxsl_h2_p4_;
}
nxsl_h2_p4_: {
double nxsl_result_ = nxsl_n_[4] + (double)(1);
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L4;
}
nxsl_n_[6] = nxsl_result_;
nxsl_tag_[6] = 1;
nxsl_dirty_[6] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h2_p5_;
}
nxsl_h2_p5_: {
double nxsl_result_ = nxsl_n_[6] * nxsl_n_[2];
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L5;
}
nxsl_n_[7] = nxsl_result_;
nxsl_tag_[7] = 1;
nxsl_dirty_[7] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h2_p6_;
}
nxsl_h2_p6_: {
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[7];
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
goto L6;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h2_p7_;
}
nxsl_h2_p7_: {
nxsl_n_[4] = nxsl_n_[6];
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h2_p8_;
}
nxsl_h2_p8_: {
(nxl_ops_++);
(nxl_edges_++);
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
do { *pc = d->bytecode + (8); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_INTERRUPT); } while (0);
}
((void)0);
goto nxsl_h2_p2_;
}
}
nxsl_h2_generic_:;
(nxl_ops_++);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (2); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[0], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (2); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[4]) < bender_unwrap_number(s[0]));
L3:;
(nxl_ops_++);
if (!bender_truthy(s[5])) {
goto L9;
}
L4:;
(nxl_ops_++);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (4); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[6] = bender_wrap_number(bender_unwrap_number(s[4]) + (double)(1));
L5:;
(nxl_ops_++);
do { if (!bender_checktype(s[6], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (5); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[2], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (5); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[7] = bender_wrap_number(bender_unwrap_number(s[6]) * bender_unwrap_number(s[2]));
L6:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (6); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[7], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (6); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[7]));
L7:;
(nxl_ops_++);
s[4] = s[6]; ((void)0);
L8:;
(nxl_ops_++);
(nxl_edges_++); if (bender_native_poll(1)) do { *pc = d->bytecode + (8); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_INTERRUPT); } while (0);
goto L2;
L9:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (9); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[1], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (9); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[5] = bender_wrap_boolean(bender_unwrap_number(s[3]) > bender_unwrap_number(s[1]));
L10:;
(nxl_ops_++);
if (!bender_truthy(s[5])) {
goto L13;
}
L11:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (11); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[2], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (11); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[2]));
L12:;
do { (nxl_vmexits_++); do { *pc = d->bytecode + (12); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
L13:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (13); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[2], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (13); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[6] = bender_wrap_number(bender_unwrap_number(s[3]) - bender_unwrap_number(s[2]));
L14:;
do { (nxl_vmexits_++); do { *pc = d->bytecode + (14); do { nx_800_edges += nxl_edges_; nx_800_fallbacks += nxl_fallbacks_; nx_800_ops += nxl_ops_; nx_800_vmexits += nxl_vmexits_; nx_800_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
}
static const BenderNativeCode nx_800_code = {nx_800,nx_800_words,nx_800_constants,nx_800_mask,15,8,3,3,3,1625030656,0,1};
#pragma STDC FP_CONTRACT OFF
static BENDER_THREAD_LOCAL uint64_t nx_801_entries, nx_801_edges, nx_801_fallbacks, nx_801_ops, nx_801_vmexits, nx_801_conts;
static const uint32_t nx_801_words[] = {66331,132123,1323,329251,853534,33883940,329502,17106949,134482186,151192326,1052,17106949,134482186,151192328,33817606,17106181,4294963996,16975393,198174,67307270,1795,67307272,1795};
static const BenderNativeConstant nx_801_constants[] = {
{BENDER_NIL,0}};
static const uint64_t nx_801_mask[] = {0x000000000003ffff};
static BenderNativeStep nx_801(BenderFiber *f, BenderFuncDef *d, uint32_t **pc) {
Bender *s = f->data + f->frame;
uint64_t nxl_edges_ = 0, nxl_fallbacks_ = 0, nxl_ops_ = 0, nxl_vmexits_ = 0, nxl_conts_ = 0;
(nx_801_entries++);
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
default: return BENDER_NATIVE_VM; }
L0:;
(nxl_ops_++);
s[3] = s[1]; ((void)0);
L1:;
(nxl_ops_++);
s[4] = s[2]; ((void)0);
L2:;
(nxl_ops_++);
s[5] = bender_wrap_integer(0); ((void)0);
L3:;
{
double nxsl_n_[10] = {0};
int nxsl_b_[10] = {0};
int nxsl_tag_[10] = {0};
int nxsl_dirty_[10] = {0};
(void)nxsl_n_; (void)nxsl_b_; (void)nxsl_tag_; (void)nxsl_dirty_;
if (!bender_checktype(s[0], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h3_generic_; }
if (!bender_checktype(s[2], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h3_generic_; }
if (!bender_checktype(s[3], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h3_generic_; }
if (!bender_checktype(s[4], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h3_generic_; }
if (!bender_checktype(s[5], BENDER_NUMBER)) {
(nxl_fallbacks_++); goto nxsl_h3_generic_; }
nxsl_n_[0] = bender_unwrap_number(s[0]);
if (!( sizeof(nxsl_n_[0]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[0])) : sizeof(nxsl_n_[0]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[0])) : __inline_isfinitel((long double)(nxsl_n_[0])))) { (nxl_fallbacks_++); goto nxsl_h3_generic_; }
nxsl_tag_[0] = 1;
nxsl_n_[2] = bender_unwrap_number(s[2]);
if (!( sizeof(nxsl_n_[2]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[2])) : sizeof(nxsl_n_[2]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[2])) : __inline_isfinitel((long double)(nxsl_n_[2])))) { (nxl_fallbacks_++); goto nxsl_h3_generic_; }
nxsl_tag_[2] = 1;
nxsl_n_[3] = bender_unwrap_number(s[3]);
if (!( sizeof(nxsl_n_[3]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[3])) : sizeof(nxsl_n_[3]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[3])) : __inline_isfinitel((long double)(nxsl_n_[3])))) { (nxl_fallbacks_++); goto nxsl_h3_generic_; }
nxsl_tag_[3] = 1;
nxsl_n_[4] = bender_unwrap_number(s[4]);
if (!( sizeof(nxsl_n_[4]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[4])) : sizeof(nxsl_n_[4]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[4])) : __inline_isfinitel((long double)(nxsl_n_[4])))) { (nxl_fallbacks_++); goto nxsl_h3_generic_; }
nxsl_tag_[4] = 1;
nxsl_n_[5] = bender_unwrap_number(s[5]);
if (!( sizeof(nxsl_n_[5]) == sizeof(float) ? __inline_isfinitef((float)(nxsl_n_[5])) : sizeof(nxsl_n_[5]) == sizeof(double) ? __inline_isfinited((double)(nxsl_n_[5])) : __inline_isfinitel((long double)(nxsl_n_[5])))) { (nxl_fallbacks_++); goto nxsl_h3_generic_; }
nxsl_tag_[5] = 1;
goto nxsl_h3_p3_;
nxsl_h3_p3_: {
nxsl_b_[6] = nxsl_n_[5] < nxsl_n_[0];
nxsl_tag_[6] = 2;
nxsl_dirty_[6] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p4_;
}
nxsl_h3_p4_: {
(nxl_ops_++);
if (!(nxsl_b_[6])) {
((void)0);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L17;
}
((void)0);
goto nxsl_h3_p5_;
}
nxsl_h3_p5_: {
nxsl_b_[7] = nxsl_n_[5] < (double)(2);
nxsl_tag_[7] = 2;
nxsl_dirty_[7] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p6_;
}
nxsl_h3_p6_: {
(nxl_ops_++);
if (!(nxsl_b_[7])) {
((void)0);
goto nxsl_h3_p11_;
}
((void)0);
goto nxsl_h3_p7_;
}
nxsl_h3_p7_: {
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L7;
}
nxsl_n_[8] = nxsl_result_;
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p8_;
}
nxsl_h3_p8_: {
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[8];
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L8;
}
nxsl_n_[9] = nxsl_result_;
nxsl_tag_[9] = 1;
nxsl_dirty_[9] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p9_;
}
nxsl_h3_p9_: {
double nxsl_result_ = nxsl_n_[3] + nxsl_n_[9];
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L9;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p10_;
}
nxsl_h3_p10_: {
(nxl_ops_++);
((void)0);
goto nxsl_h3_p14_;
}
nxsl_h3_p11_: {
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L11;
}
nxsl_n_[8] = nxsl_result_;
nxsl_tag_[8] = 1;
nxsl_dirty_[8] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p12_;
}
nxsl_h3_p12_: {
double nxsl_result_ = nxsl_n_[4] * nxsl_n_[8];
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L12;
}
nxsl_n_[9] = nxsl_result_;
nxsl_tag_[9] = 1;
nxsl_dirty_[9] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p13_;
}
nxsl_h3_p13_: {
double nxsl_result_ = nxsl_n_[3] - nxsl_n_[9];
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L13;
}
nxsl_n_[3] = nxsl_result_;
nxsl_tag_[3] = 1;
nxsl_dirty_[3] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p14_;
}
nxsl_h3_p14_: {
double nxsl_result_ = nxsl_n_[4] + nxsl_n_[2];
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L14;
}
nxsl_n_[4] = nxsl_result_;
nxsl_tag_[4] = 1;
nxsl_dirty_[4] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p15_;
}
nxsl_h3_p15_: {
double nxsl_result_ = nxsl_n_[5] + (double)(1);
if (!( sizeof(nxsl_result_) == sizeof(float) ? __inline_isfinitef((float)(nxsl_result_)) : sizeof(nxsl_result_) == sizeof(double) ? __inline_isfinited((double)(nxsl_result_)) : __inline_isfinitel((long double)(nxsl_result_)))) {
(nxl_fallbacks_++);
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
goto L15;
}
nxsl_n_[5] = nxsl_result_;
nxsl_tag_[5] = 1;
nxsl_dirty_[5] = 1;
(nxl_ops_++);
((void)0);
goto nxsl_h3_p16_;
}
nxsl_h3_p16_: {
(nxl_ops_++);
(nxl_edges_++);
if (bender_native_poll(1)) {
if (nxsl_dirty_[3]) {
  if (nxsl_tag_[3] == 1) s[3] = bender_wrap_number(nxsl_n_[3]);
  else if (nxsl_tag_[3] == 2) s[3] = bender_wrap_boolean(nxsl_b_[3]);
  else s[3] = bender_wrap_nil();
}
if (nxsl_dirty_[4]) {
  if (nxsl_tag_[4] == 1) s[4] = bender_wrap_number(nxsl_n_[4]);
  else if (nxsl_tag_[4] == 2) s[4] = bender_wrap_boolean(nxsl_b_[4]);
  else s[4] = bender_wrap_nil();
}
if (nxsl_dirty_[5]) {
  if (nxsl_tag_[5] == 1) s[5] = bender_wrap_number(nxsl_n_[5]);
  else if (nxsl_tag_[5] == 2) s[5] = bender_wrap_boolean(nxsl_b_[5]);
  else s[5] = bender_wrap_nil();
}
if (nxsl_dirty_[6]) {
  if (nxsl_tag_[6] == 1) s[6] = bender_wrap_number(nxsl_n_[6]);
  else if (nxsl_tag_[6] == 2) s[6] = bender_wrap_boolean(nxsl_b_[6]);
  else s[6] = bender_wrap_nil();
}
if (nxsl_dirty_[7]) {
  if (nxsl_tag_[7] == 1) s[7] = bender_wrap_number(nxsl_n_[7]);
  else if (nxsl_tag_[7] == 2) s[7] = bender_wrap_boolean(nxsl_b_[7]);
  else s[7] = bender_wrap_nil();
}
if (nxsl_dirty_[8]) {
  if (nxsl_tag_[8] == 1) s[8] = bender_wrap_number(nxsl_n_[8]);
  else if (nxsl_tag_[8] == 2) s[8] = bender_wrap_boolean(nxsl_b_[8]);
  else s[8] = bender_wrap_nil();
}
if (nxsl_dirty_[9]) {
  if (nxsl_tag_[9] == 1) s[9] = bender_wrap_number(nxsl_n_[9]);
  else if (nxsl_tag_[9] == 2) s[9] = bender_wrap_boolean(nxsl_b_[9]);
  else s[9] = bender_wrap_nil();
}
do { *pc = d->bytecode + (16); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_INTERRUPT); } while (0);
}
((void)0);
goto nxsl_h3_p3_;
}
}
nxsl_h3_generic_:;
(nxl_ops_++);
do { if (!bender_checktype(s[5], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (3); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[0], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (3); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[5]) < bender_unwrap_number(s[0]));
L4:;
(nxl_ops_++);
if (!bender_truthy(s[6])) {
goto L17;
}
L5:;
(nxl_ops_++);
do { if (!bender_checktype(s[5], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (5); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[7] = bender_wrap_boolean(bender_unwrap_number(s[5]) < (double)(2));
L6:;
(nxl_ops_++);
if (!bender_truthy(s[7])) {
goto L11;
}
L7:;
(nxl_ops_++);
do { if (!bender_checktype(s[5], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (7); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[8] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L8:;
(nxl_ops_++);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (8); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[8], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (8); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[9] = bender_wrap_number(bender_unwrap_number(s[4]) * bender_unwrap_number(s[8]));
L9:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (9); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[9], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (9); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[9]));
L10:;
(nxl_ops_++);
goto L14;
L11:;
(nxl_ops_++);
do { if (!bender_checktype(s[5], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (11); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[8] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L12:;
(nxl_ops_++);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (12); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[8], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (12); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[9] = bender_wrap_number(bender_unwrap_number(s[4]) * bender_unwrap_number(s[8]));
L13:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (13); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[9], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (13); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[3] = bender_wrap_number(bender_unwrap_number(s[3]) - bender_unwrap_number(s[9]));
L14:;
(nxl_ops_++);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (14); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[2], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (14); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[4] = bender_wrap_number(bender_unwrap_number(s[4]) + bender_unwrap_number(s[2]));
L15:;
(nxl_ops_++);
do { if (!bender_checktype(s[5], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (15); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[5] = bender_wrap_number(bender_unwrap_number(s[5]) + (double)(1));
L16:;
(nxl_ops_++);
(nxl_edges_++); if (bender_native_poll(1)) do { *pc = d->bytecode + (16); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_INTERRUPT); } while (0);
goto L3;
L17:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (17); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[1], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (17); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[6] = bender_wrap_boolean(bender_unwrap_number(s[3]) > bender_unwrap_number(s[1]));
L18:;
(nxl_ops_++);
if (!bender_truthy(s[6])) {
goto L21;
}
L19:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (19); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (19); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) + bender_unwrap_number(s[4]));
L20:;
do { (nxl_vmexits_++); do { *pc = d->bytecode + (20); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
L21:;
(nxl_ops_++);
do { if (!bender_checktype(s[3], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (21); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
do { if (!bender_checktype(s[4], BENDER_NUMBER)) { (nxl_fallbacks_++); do { *pc = d->bytecode + (21); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } } while (0);
s[7] = bender_wrap_number(bender_unwrap_number(s[3]) - bender_unwrap_number(s[4]));
L22:;
do { (nxl_vmexits_++); do { *pc = d->bytecode + (22); do { nx_801_edges += nxl_edges_; nx_801_fallbacks += nxl_fallbacks_; nx_801_ops += nxl_ops_; nx_801_vmexits += nxl_vmexits_; nx_801_conts += nxl_conts_; nxl_edges_ = nxl_fallbacks_ = nxl_ops_ = nxl_vmexits_ = nxl_conts_ = 0; } while (0); return (BENDER_NATIVE_VM); } while (0); } while (0);
}
static const BenderNativeCode nx_801_code = {nx_801,nx_801_words,nx_801_constants,nx_801_mask,23,10,3,3,3,1625030656,0,1};
