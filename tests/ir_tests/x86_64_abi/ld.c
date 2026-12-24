/* long double and _Complex long double (callee side): x87 class arguments go
 * to memory (16-byte aligned), results come back in st(0) -- a _Complex long
 * double in st(0) and st(1) (COMPLEX_X87) -- and va_arg reads them from the
 * overflow area. */
#include <stdarg.h>
struct LD { char c; long double x; };
long double l_add(long double a, long double b) { return a + b; }
long double l_mix(int i, long double a, double d, long double b, float f, int j) { return i + a * 10 + d * 100 + b * 1000 + f * 1e4 + j * 1e5; }
long double l_many(int a, int b, int c, int d, int e, int f, int g, long double x, int h, long double y)
{
  return a + b + c + d + e + f + g + h + x * 100 + y * 1000;
}
long double l_third(void) { return 1.0L / 3; }
int l_cmp(long double a, long double b) { return (a < b) + 2 * (a == b); }
struct LD l_struct(struct LD s, long double k) { s.c++; s.x *= k; return s; }
long double l_va(int n, ...)
{
  va_list ap;
  long double s = 0;
  va_start(ap, n);
  for (int i = 0; i < n; i++)
    s = s * 10 + (i & 1 ? va_arg(ap, int) : va_arg(ap, long double));
  va_end(ap);
  return s;
}
_Complex long double lc_mul(_Complex long double a, _Complex long double b) { return a * b; }
_Complex long double lc_div(_Complex long double a, _Complex long double b) { return a / b; }
_Complex long double lc_make(long double re, int k, long double im)
{
  _Complex long double z;
  __real__ z = re * k;
  __imag__ z = im;
  return z;
}
long double lc_abs2(_Complex long double z, double w) { return __real__ z * __real__ z + __imag__ z * __imag__ z + w; }
