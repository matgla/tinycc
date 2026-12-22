#include <stdio.h>

struct bf3
{
  unsigned bf : 3;
};

__attribute__((noinline)) void show_ll(int _Complex z, unsigned char c)
{
  printf("%lld %lld\n", (long long)__real__(z + c), (long long)__imag__(z + c));
  printf("%lld %lld\n", (long long)__real__(z - c), (long long)__imag__(z - c));
  printf("%lld %lld\n", (long long)__real__(z * c), (long long)__imag__(z * c));
  int _Complex q = (z + c) / 2;
  printf("%d %d\n", __real__ q, __imag__ q);
}

__attribute__((noinline)) void show_us(int _Complex z, unsigned short c)
{
  printf("%lld %lld\n", (long long)__real__(z + c), (long long)__imag__(z + c));
  printf("%lld %lld\n", (long long)__real__(z - c), (long long)__imag__(z - c));
}

__attribute__((noinline)) void show_bool(int _Complex z, _Bool c)
{
  printf("%lld %lld\n", (long long)__real__(z + c), (long long)__imag__(z + c));
}

__attribute__((noinline)) void show_bf(int _Complex z, struct bf3 s)
{
  printf("%lld %lld\n", (long long)__real__(z + s.bf), (long long)__imag__(z + s.bf));
  printf("%lld %lld\n", (long long)__real__(z - s.bf), (long long)__imag__(z - s.bf));
}

__attribute__((noinline)) void show_llong_u(long long _Complex z, unsigned int c)
{
  printf("%lld %lld\n", (long long)__real__(z + c), (long long)__imag__(z + c));
  printf("%lld %lld\n", (long long)__real__(z - c), (long long)__imag__(z - c));
}

__attribute__((noinline)) void show_uint_signed(unsigned int _Complex z, int c)
{
  printf("%llu %llu\n", (unsigned long long)__real__(z + c), (unsigned long long)__imag__(z + c));
  printf("%llu %llu\n", (unsigned long long)__real__(z - c), (unsigned long long)__imag__(z - c));
}

__attribute__((noinline)) void show_uchar_sub(unsigned char _Complex z, unsigned char c)
{
  printf("%lld %lld\n", (long long)__real__(z - c), (long long)__imag__(z - c));
}

__attribute__((noinline)) void show_llong_ull(long long _Complex z, unsigned long long c)
{
  printf("%llu %llu\n", (unsigned long long)__real__(z + c), (unsigned long long)__imag__(z + c));
}

int main(void)
{
  int _Complex z;
  __real__ z = -20;
  __imag__ z = -8;
  show_ll(z, 1);
  show_us(z, 1);
  show_bool(z, 1);
  struct bf3 s;
  s.bf = 1;
  show_bf(z, s);

  long long _Complex zl;
  __real__ zl = -20;
  __imag__ zl = -8;
  show_llong_u(zl, 1);

  unsigned int _Complex zu;
  __real__ zu = 5;
  __imag__ zu = 3;
  show_uint_signed(zu, -10);

  unsigned char _Complex zc;
  __real__ zc = 10;
  __imag__ zc = 10;
  show_uchar_sub(zc, 20);

  long long _Complex zl2;
  __real__ zl2 = 5;
  __imag__ zl2 = 3;
  show_llong_ull(zl2, 18446744073709551610ULL);
  return 0;
}
