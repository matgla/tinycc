/* docs/bugs: constants and builtins folded, converted or classified wrongly. */
#include <complex.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NI __attribute__((noinline))

/* A folded or constant-evaluated call keeps the side effects of its arguments. */
int n;
NI int abs_arg(int c) { return abs((n++, -3)); }
NI int sqrt_arg(int c)
{
  double r = sqrt((c && n++, 9.0));
  return (int)r;
}
NI int pow_arg(int c)
{
  double r = pow(2.0, (n += 5, 3.0));
  return (int)r;
}
static inline int sq(int x) { return x * x; }
NI int eval_arg(void) { return sq((n++, 3)); }

/* __builtin_fpclassify of a runtime value. */
#define C(x) __builtin_fpclassify(0, 1, 4, 3, 2, x)
NI int class_d(double a) { return C(a); }
NI int class_f(float a) { return C(a); }
NI int class_h(_Float16 *a) { return C(*a); }

/* A static initializer's complex division is what __divdc3 computes. */
static _Complex double q[] = {
    __builtin_complex(1.0, 1.0) / __builtin_complex(1.0, 2.0),
    __builtin_complex(1.0, 1.0) / 2.0,
    __builtin_complex(1.0, 1.0) / __builtin_complex(0.0, 0.0),
    __builtin_complex(1.0, 1.0) / __builtin_complex(__builtin_inf(), 1.0),
    __builtin_complex(__builtin_inf(), 1.0) / __builtin_complex(2.0, 1.0),
    __builtin_complex(3.0, -7.0) / __builtin_complex(0.25, -5.0),
    __builtin_complex(1e308, 1e308) / __builtin_complex(1e308, 1e307),
    __builtin_complex(1e-308, 3e-320) / __builtin_complex(2e-310, -1e-309),
};
NI _Complex double quotient(double a, double b, double c, double d)
{
  return __builtin_complex(a, b) / __builtin_complex(c, d);
}
static int same(double a, double b) { return a == b || (a != a && b != b); }
static int same_c(_Complex double a, _Complex double b)
{
  return same(__real__ a, __real__ b) && same(__imag__ a, __imag__ b);
}

/* A hexadecimal constant is rounded once, to its own type. */
static void pf(float f)
{
  unsigned u;
  memcpy(&u, &f, 4);
  printf("%08x ", u);
}
static void pd(double d)
{
  unsigned long long u;
  memcpy(&u, &d, 8);
  printf("%016llx ", u);
}

/* An imaginary integer constant has the integer constant's type. */
_Static_assert(sizeof(5000000000LLi) == 16, "long long");
_Static_assert(sizeof(1i) == 8 && sizeof(1Ui) == 8 && sizeof(3Li) == 8, "int");
_Static_assert(sizeof(1ULLi) == 16 && sizeof(0x100000000i) == 16, "wide");
_Static_assert(_Generic(3Ui, unsigned _Complex: 1, default: 0), "unsigned");

int main(void)
{
  int x = abs_arg(1);
  printf("%d %d ", x, n);
  x = sqrt_arg(1);
  printf("%d %d ", x, n);
  x = pow_arg(1);
  printf("%d %d ", x, n);
  x = eval_arg();
  printf("%d %d\n", x, n);

  double d[] = {1.0, -0.0, __builtin_inf(), -__builtin_inf(), __builtin_nan(""), DBL_MIN, DBL_MIN / 2,
                -DBL_MIN / 4, 4.9e-324, DBL_MAX, 0.0};
  float f[] = {1.0f, -0.0f, __builtin_inff(), -__builtin_inff(), __builtin_nanf(""), FLT_MIN, FLT_MIN / 2,
               -FLT_MIN / 4, 1.4e-45f, FLT_MAX, 0.0f};
  _Float16 h[] = {1.0f16,     -0.0f16, 1e10f,     -1e10f,   __builtin_nanf(""), 6.104e-5f16,
                  3e-5f16, -1e-5f16, 6e-8f16, 65504.0f16, 0.0f16};
  for (int i = 0; i < 11; i++)
    printf("%d", class_d(d[i]));
  printf(" ");
  for (int i = 0; i < 11; i++)
    printf("%d", class_f(f[i]));
  printf(" ");
  for (int i = 0; i < 11; i++)
    printf("%d", class_h(&h[i]));
  int k = 4;
  x = __builtin_fpclassify(100, 200, 300, 400, 500, d[k++]);
  printf(" %d %d\n", x, k);

  printf("%d %d %d %d ", (int)(7.9 + 2.0 * I), (int)(7.9f + 2.0f * I), (unsigned char)(7.9 + 2.0 * I),
         (int)(int _Complex)(7 + 9 * I));
  printf("%d %d %d %d\n", (_Bool)(1.5f + 0.0f * I), (_Bool)(3i), (_Bool)(5 + 0i), (_Bool)(0.0 + 2.0 * I));
  int _Complex a = (int _Complex)(7.5 - 9.5 * I);
  unsigned char _Complex b = (unsigned char _Complex)(200.5f + 3.0f * I);
  long long _Complex c = (long long _Complex)(1e12 + -2.0 * I);
  short _Complex s = (short _Complex)(-1.5 + 300.0 * I);
  printf("%d %d %d %d %lld %lld %d %d\n", __real__ a, __imag__ a, __real__ b, __imag__ b, __real__ c, __imag__ c,
         __real__ s, __imag__ s);

  printf("%d%d%d%d%d%d%d%d\n", same_c(q[0], quotient(1, 1, 1, 2)), same_c(q[1], quotient(1, 1, 2, 0)),
         same_c(q[2], quotient(1, 1, 0, 0)), same_c(q[3], quotient(1, 1, __builtin_inf(), 1)),
         same_c(q[4], quotient(__builtin_inf(), 1, 2, 1)), same_c(q[5], quotient(3, -7, 0.25, -5)),
         same_c(q[6], quotient(1e308, 1e308, 1e308, 1e307)),
         same_c(q[7], quotient(1e-308, 3e-320, 2e-310, -1e-309)));

  pf(0x1.000001000000001p0f);
  pd(0x1.0000000000000001p-1075);
  pf(0x1.8p-150f);
  pf(0x1.fffffe0000001p127f);
  pd(0x1.000000000000080001p0);
  printf("\n");

  long long _Complex z = 5000000000LLi + 7;
  unsigned long long _Complex u = 18446744073709551615ULLi;
  unsigned _Complex v = 4000000000Ui;
  printf("%lld %lld %llu %u %d ", __real__ z, __imag__ z, __imag__ u, __imag__ v, __imag__ 0xffffffffUi > 0);
  z = z * 2i;
  printf("%lld %lld\n", __real__ z, __imag__ z);
  return 0;
}
