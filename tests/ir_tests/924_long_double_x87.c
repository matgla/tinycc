/* long double and _Complex long double: arithmetic, conversions, calls (by
 * value, past the registers, varargs, returns), constants and the builtins.
 * On x86_64 this is the x87 80-bit format (16-byte slots, st(0) returns,
 * COMPLEX_X87); on ARM long double is double.  Only values exact in both are
 * printed, and the format's limits are checked against <float.h>. */
#include <stdarg.h>
#include <stdio.h>
#include <float.h>

struct S { char c; long double x; int tail; };

__attribute__((noinline)) long double add3(long double a, long double b, long double c) { return a + b + c; }
__attribute__((noinline)) long double many(int a, double b, long double c, int d, long double e, double f, int g, int h, int i,
                                           int j, long double k)
{
  return a + b + c + d + e + f + g + h + i + j + k;
}
__attribute__((noinline)) long double sumv(int n, ...)
{
  va_list ap;
  long double s = 0;
  va_start(ap, n);
  for (int i = 0; i < n; i++)
    s += i & 1 ? va_arg(ap, double) : va_arg(ap, long double);
  va_end(ap);
  return s;
}
__attribute__((noinline)) _Complex long double cmul(_Complex long double a, _Complex long double b) { return a * b; }
__attribute__((noinline)) _Complex long double cdiv(_Complex long double a, _Complex long double b) { return a / b; }
__attribute__((noinline)) _Complex long double cret(long double re, long double im)
{
  _Complex long double z;
  __real__ z = re;
  __imag__ z = im;
  return z;
}
__attribute__((noinline)) struct S pass(struct S s) { s.x *= 2; s.tail++; return s; }

static void pz(const char *n, _Complex long double z) { printf("%s %g %g\n", n, (double)__real__ z, (double)__imag__ z); }

int main(void)
{
  volatile long double third = 1.0L / 3, one = 1.0L;
  long double x = 2.5L, y = -0.75L;
  unsigned long long big = 0xFFFFFFFFFFFFF800ull;
  long long neg = -123456789012345ll;

  printf("arith %g %g %g %g\n", (double)(x + y), (double)(x - y), (double)(x * y), (double)(x / -y * 3));
  printf("cmp %d %d %d %d\n", x > y, x == 2.5L, y >= 0, third * 3 == one);
  printf("conv %d %u %lld %llu\n", (int)x, (unsigned)(x * 4), (long long)(neg * 1.0L), (unsigned long long)(long double)big);
  printf("float %d %g\n", (float)third > 0.333f, (double)(long double)0.1f);
  printf("calls %g %g %g\n", (double)add3(x, y, 1), (double)many(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11),
         (double)sumv(4, 1.5L, 2.0, 0.25L, 4.0));
  struct S s = {'a', 1.25L, 41};
  s = pass(s);
  printf("struct %c %g %d %d\n", s.c, (double)s.x, s.tail, (int)_Alignof(long double) >= 8);

  _Complex long double a = 1.5L + 2.0Li, b = -0.5L + 0.25Li;
  pz("add", a + b);
  pz("mul", cmul(a, b));
  pz("div", cdiv(a, b));
  pz("divr", a / 2);
  pz("ret", cret(3, -4));
  pz("neg", -a);
  pz("conj", ~a);
  _Complex double d = a;
  _Complex long double e = d;
  pz("conv", e + (_Complex float)b);
  printf("parts %g %g %d\n", (double)__real__ a, (double)__imag__ a, a == a && a != b);

  /* the format's limits are what <float.h> says */
  volatile long double eps = LDBL_EPSILON, max = LDBL_MAX, min = LDBL_MIN;
  printf("eps %d %d\n", one + eps != one, one + eps / 2 == one);
  printf("max %d %d %d\n", __builtin_isinf(max * 2), !__builtin_isinf(max), __builtin_isfinite(max));
  printf("min %d %d %d\n", __builtin_isnormal(min), !__builtin_isnormal(min / 2), min / 2 > 0);
  printf("mant %d %d\n", LDBL_MANT_DIG == __LDBL_MANT_DIG__, sizeof(long double) >= sizeof(double));
  printf("sign %d %d %g %g\n", __builtin_signbit(-third) != 0, __builtin_signbit(third) != 0,
         (double)__builtin_fabsl(-x), (double)__builtin_copysignl(x, y));
  printf("minmax %g %g\n", (double)__builtin_fmaxl(x, y), (double)__builtin_fminl(x, y));
  return 0;
}
