#include <stdio.h>
#include <stdint.h>
#include <complex.h>

__attribute__((noinline)) unsigned _Complex int uabs(int x)
{
  return (unsigned)(x < 0 ? -x : x) + 7u * I;
}

__attribute__((noinline)) unsigned long ulabs(int _Complex z)
{
  return (unsigned long)(__imag__ z);
}

__attribute__((noinline)) unsigned _BitInt(20) llabs(long long x)
{
  return (unsigned _BitInt(20))(x + 40000);
}

__attribute__((noinline)) intmax_t imaxabs(unsigned _BitInt(20) x)
{
  return (intmax_t)(x + 5);
}

__attribute__((noinline)) int abs(int x) __asm__("my_custom_abs");
__attribute__((noinline)) int abs(int x)
{
  return x + 100;
}

int main(void)
{
  unsigned _Complex int a = uabs(-5);
  int _Complex z;
  __real__ z = 3;
  __imag__ z = 9;
  unsigned long b = ulabs(z);
  unsigned _BitInt(20) c = llabs(95);
  intmax_t d = imaxabs(35);
  int e = abs(-5);
  printf("%d %lu %u %lld %d\n",
         (int)__real__ a + (int)__imag__ a * 100,
         b, (unsigned)c, (long long)d, e);
  return 0;
}
