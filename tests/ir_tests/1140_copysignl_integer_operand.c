#include <stdio.h>

__attribute__((noinline)) long double cs_int_double(int a, double b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_int_int(int a, int b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_int_float(int a, float b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_float_int(float a, int b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_ll_ll(long long a, long long b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_uint_int(unsigned int a, int b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_short_int(short a, int b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_float_float(float a, float b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_double_double(double a, double b)
{
  return __builtin_copysignl(a, b);
}
__attribute__((noinline)) long double cs_ld_ld(long double a, long double b)
{
  return __builtin_copysignl(a, b);
}

int main(void)
{
  printf("%g\n", (double)cs_int_double(3, -1.0));
  printf("%g\n", (double)cs_int_double(-3, 1.0));
  printf("%g\n", (double)cs_int_int(3, -1));
  printf("%g\n", (double)cs_int_int(-3, 1));
  printf("%g\n", (double)cs_int_float(3, -1.0f));
  printf("%g\n", (double)cs_float_int(2.5f, -1));
  printf("%g\n", (double)cs_ll_ll(5LL, -1LL));
  printf("%g\n", (double)cs_ll_ll(-5LL, 1LL));
  printf("%g\n", (double)cs_uint_int(7U, -1));
  printf("%g\n", (double)cs_short_int(-4, 1));
  printf("%g\n", (double)cs_float_float(2.5f, -1.0f));
  printf("%g\n", (double)cs_double_double(2.71, -1.0));
  printf("%g\n", (double)cs_ld_ld(2.71L, -1.0L));
  return 0;
}
