/* _Complex arguments and results (caller side), see cx.c. */
#include <stdio.h>
_Complex float c_fadd(_Complex float, _Complex float);
_Complex double c_dmul(_Complex double, _Complex double, int);
_Complex double c_ddiv(double, _Complex double, _Complex double);
_Complex float c_fdiv(_Complex float, _Complex float);
double c_mix(int, _Complex double, double, _Complex float, long, _Complex double);
_Complex double c_many(_Complex double, _Complex double, _Complex double, _Complex double, _Complex double);
_Complex float c_fmany(_Complex float, _Complex float, _Complex float, _Complex float, _Complex float, _Complex float,
                       _Complex float, _Complex float, _Complex float);
_Complex int c_int(_Complex int, int);
_Complex long long c_ll(_Complex long long, _Complex long long);
_Complex short c_short(_Complex short);
_Complex char c_char(_Complex char, _Complex long long);
#define P(z) printf("%g %g\n", (double)__real__ (z), (double)__imag__ (z))
int main(void)
{
  volatile double v = 2.0;
  P(c_fadd(1.5f + 2.0if, 3.0f - 1.0if));
  P(c_dmul(1 + 2i, 3 - 4i, 2));
  P(c_ddiv(v, 4 + 6i, 2 + 2i));
  P(c_fdiv(4.0f + 6.0if, 2.0f + 2.0if));
  printf("%.0f\n", c_mix(1, 2 + 3i, 4, 5.0f + 6.0if, 7, 8 + 9i));
  P(c_many(1 + 1i, 2 + 2i, 3 + 3i, 4 + 4i, 5 + 5i));
  P(c_fmany(1, 2i, 3, 4i, 5, 6i, 7, 8i, 9 + 9i));
  _Complex int a = 3 + 4i;
  _Complex long long b = 5 + 6i;
  P(c_int(a, 3));
  P(c_ll(b, b + 1));
  P(c_ll(5 + 6i, 6 + 7i));
  P(c_short(7 + 8i));
  P(c_char(1 + 2i, b));
  return 0;
}
