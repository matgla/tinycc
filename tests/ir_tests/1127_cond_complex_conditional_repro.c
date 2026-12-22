#include <stdio.h>
#include <complex.h>

#define NI __attribute__((noinline))

NI void select_double(int c, double _Complex z, double _Complex w)
{
  double _Complex g = c ? z : w;
  printf("%.1f %.1f\n", creal(g), cimag(g));
}

NI void select_int(int c, int _Complex z, int _Complex w)
{
  int _Complex g = c ? z : w;
  printf("%d %d\n", __real__ g, __imag__ g);
}

NI void select_short(int c, short _Complex z, short _Complex w)
{
  short _Complex g = c ? z : w;
  printf("%d %d\n", __real__ g, __imag__ g);
}

NI void direct_double(int c, double _Complex z, double _Complex w)
{
  printf("%.1f %.1f\n", creal(c ? z : w), cimag(c ? z : w));
}

NI void select_mixed(int c, float _Complex z, double _Complex w)
{
  double _Complex g = c ? z : w;
  printf("%.1f %.1f\n", creal(g), cimag(g));
}

NI void arithmetic_int(int c, int _Complex z, int _Complex w)
{
  int _Complex g = (c ? w : z) + z;
  printf("%d %d\n", __real__ g, __imag__ g);
}

NI void unary_double(int c, double _Complex z, double _Complex w)
{
  double _Complex g = -(c ? z : w);
  double _Complex h = ~(c ? z : w);
  printf("%.1f %.1f\n", creal(g), cimag(g));
  printf("%.1f %.1f\n", creal(h), cimag(h));
}

NI void direct_parts_int(int c, int _Complex z, int _Complex w)
{
  printf("%d %d\n", __real__(c ? z : w), __imag__(c ? z : w));
}

int main(void)
{
  int _Complex zi, wi;
  short _Complex zs, ws;
  __real__ zi = 5; __imag__ zi = 6;
  __real__ wi = 1; __imag__ wi = 2;
  __real__ zs = 5; __imag__ zs = 6;
  __real__ ws = 1; __imag__ ws = 2;

  select_double(1, 1.0 + 2.0 * I, 7.0 + 8.0 * I);
  select_double(0, 1.0 + 2.0 * I, 7.0 + 8.0 * I);
  select_int(1, zi, wi);
  select_int(0, zi, wi);
  select_short(1, zs, ws);
  select_short(0, zs, ws);
  direct_double(1, 1.0 + 2.0 * I, 7.0 + 8.0 * I);
  direct_double(0, 1.0 + 2.0 * I, 7.0 + 8.0 * I);
  select_mixed(1, 1.0f + 2.0f * I, 7.0 + 8.0 * I);
  select_mixed(0, 1.0f + 2.0f * I, 7.0 + 8.0 * I);
  arithmetic_int(1, zi, wi);
  arithmetic_int(0, zi, wi);
  unary_double(1, 1.0 + 2.0 * I, 7.0 + 8.0 * I);
  unary_double(0, 1.0 + 2.0 * I, 7.0 + 8.0 * I);
  direct_parts_int(1, zi, wi);
  direct_parts_int(0, zi, wi);
  return 0;
}
