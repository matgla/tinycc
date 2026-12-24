#include <stdio.h>
#include <complex.h>

__attribute__((noinline)) double _Complex div_scalar_add(double _Complex a)
{
  return a / 2 + a;
}

__attribute__((noinline)) double _Complex scalar_add_div(double _Complex a)
{
  return a + 3 / a;
}

__attribute__((noinline)) double _Complex div_complex_add(double _Complex a, double _Complex b)
{
  return a / b + a;
}

__attribute__((noinline)) double _Complex int_div_add(double _Complex a, int b)
{
  return b / a + a;
}

__attribute__((noinline)) double _Complex div_complex_sub(double _Complex a, double _Complex b)
{
  return a / b - a;
}

__attribute__((noinline)) double _Complex div_complex_mul(double _Complex a, double _Complex b)
{
  return a / b * a;
}

int main(void)
{
  double _Complex a = 1 + 2 * I;
  double _Complex b = 3 + 4 * I;
  double _Complex r;

  r = div_scalar_add(a);
  printf("%g %g\n", (double)creal(r), (double)cimag(r));
  r = scalar_add_div(a);
  printf("%g %g\n", (double)creal(r), (double)cimag(r));
  r = div_complex_add(a, b);
  printf("%g %g\n", (double)creal(r), (double)cimag(r));
  r = int_div_add(a, 3);
  printf("%g %g\n", (double)creal(r), (double)cimag(r));
  r = div_complex_sub(a, b);
  printf("%g %g\n", (double)creal(r), (double)cimag(r));
  r = div_complex_mul(a, b);
  printf("%g %g\n", (double)creal(r), (double)cimag(r));
  return 0;
}
