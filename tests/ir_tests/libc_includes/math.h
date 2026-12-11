#pragma once

double sin(double arg);
double cos(double arg);
double tan(double arg);
double asin(double arg);
double acos(double arg);
double atan(double arg);
double atan2(double y, double x);
double sinh(double arg);
double cosh(double arg);
double tanh(double arg);
double exp(double arg);
double log(double arg);
double log10(double arg);
double pow(double base, double exponent);
double sqrt(double arg);
double cbrt(double arg);
double ceil(double arg);
double floor(double arg);
double round(double arg);
double trunc(double arg);
double fabs(double arg);
double fmod(double x, double y);
double remainder(double x, double y);

float sinf(float arg);
float cosf(float arg);
float tanf(float arg);
float asinf(float arg);
float acosf(float arg);
float atanf(float arg);
float atan2f(float y, float x);
float sinhf(float arg);
float coshf(float arg);
float tanhf(float arg);
float expf(float arg);
float logf(float arg);
float log10f(float arg);
float powf(float base, float exponent);
float sqrtf(float arg);
float cbrtf(float arg);
float ceilf(float arg);
float floorf(float arg);
float roundf(float arg);
float truncf(float arg);
float fabsf(float arg);
float fmodf(float x, float y);
float remainderf(float x, float y);

/* C99 functions newlib's libm defines (2026-12-10: a review program calling fminf got an implicit int
   declaration and a false o0 verdict) */
double exp2(double x);
double expm1(double x);
double log2(double x);
double log1p(double x);
double logb(double x);
double hypot(double x, double y);
double fmin(double x, double y);
double fmax(double x, double y);
double fdim(double x, double y);
double fma(double x, double y, double z);
double copysign(double x, double y);
double nextafter(double x, double y);
double asinh(double x);
double acosh(double x);
double atanh(double x);
double erf(double x);
double erfc(double x);
double tgamma(double x);
double lgamma(double x);
double rint(double x);
double nearbyint(double x);
double ldexp(double x, int e);
double scalbn(double x, int e);
double frexp(double x, int *e);
double modf(double x, double *ip);
long lround(double x);
long long llround(double x);
long lrint(double x);
long long llrint(double x);
int ilogb(double x);
double remquo(double x, double y, int *e);
double nan(const char *tag);
double scalbln(double x, long e);
float exp2f(float x);
float expm1f(float x);
float log2f(float x);
float log1pf(float x);
float logbf(float x);
float hypotf(float x, float y);
float fminf(float x, float y);
float fmaxf(float x, float y);
float fdimf(float x, float y);
float fmaf(float x, float y, float z);
float copysignf(float x, float y);
float nextafterf(float x, float y);
float asinhf(float x);
float acoshf(float x);
float atanhf(float x);
float erff(float x);
float erfcf(float x);
float tgammaf(float x);
float lgammaf(float x);
float rintf(float x);
float nearbyintf(float x);
float ldexpf(float x, int e);
float scalbnf(float x, int e);
float frexpf(float x, int *e);
float modff(float x, float *ip);
long lroundf(float x);
long long llroundf(float x);
long lrintf(float x);
long long llrintf(float x);
int ilogbf(float x);
float remquof(float x, float y, int *e);
float nanf(const char *tag);
float scalblnf(float x, long e);

#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, (x))
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define isnormal(x) (fpclassify(x) == FP_NORMAL)
#define signbit(x) __builtin_signbit(x)

#define M_E 2.7182818284590452354
#define M_PI 3.14159265358979323846

#define HUGE_VAL (__builtin_huge_val())
#define INFINITY (__builtin_inff())
#define NAN (__builtin_nanf(""))