/* Structs aligned past 8 passed on the stack (callee side): the slot takes
 * the struct's alignment (16, 32), so the caller realigns its argument area. */
#include <stdarg.h>
struct __attribute__((aligned(32))) A32 { double a, b, c, d; };
struct __attribute__((aligned(16))) A16 { long long a, b, c; };
double al_plain(int i, struct A32 x, double d, struct A16 y, int j)
{
  return i + x.a * 10 + x.b * 100 + x.c * 1000 + x.d * 1e4 + d * 1e5 + y.a * 1e6 + y.c * 1e7 + j * 1e8;
}
double al_after_regs(double a, double b, double c, double d, double e, double f, double g, double h, double k,
                     struct A32 x)
{
  return a + b + c + d + e + f + g + h + k + x.a * 100 + x.d * 1000;
}
struct A32 al_va(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  while (n--)
    va_arg(ap, double);
  struct A32 r = va_arg(ap, struct A32);
  va_end(ap);
  return r;
}
