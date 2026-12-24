/* docs/bugs/asm-input-int64-immediate-loses-high-word.md
 *
 * A 64-bit constant that reaches an inline-asm input as an immediate must get
 * BOTH words loaded; the high word of the pair must not be left to whatever the
 * register happened to hold. */
#include <stdio.h>

/* The report's reproducer (out/e5.c), unchanged. */
__attribute__((noinline)) long long f(int n, int c)
{
  int k = 100;
  long long o2;
  asm volatile("" : "=r"(o2) : "0"((long long)k));
  if (c) k = 3;
  return o2 + k + n;
}

/* The same shape with the 64-bit constant given directly (out/e7.c `g`). */
__attribute__((noinline)) long long g(int n)
{
  long long o2;
  asm volatile("" : "=r"(o2) : "0"(0x100000005LL));
  return o2 + n;
}

/* out/e10.c: a negative and an unsigned zero-extended 64-bit constant. */
__attribute__((noinline)) long long neg(int n)
{
  long long o2;
  asm volatile("" : "=r"(o2) : "0"(-0x100000003LL));
  return o2 + n;
}

__attribute__((noinline)) unsigned long long uns(int n)
{
  unsigned long long o2;
  asm volatile("" : "=r"(o2) : "0"(0xFFFFFFFF00000005ULL));
  return o2 + n;
}

/* Neighbouring cases that are correct today and must stay correct: a 32-bit
 * immediate input and a 64-bit input that is a runtime value. */
__attribute__((noinline)) int w32(int n)
{
  int k = 100;
  int o2;
  asm volatile("" : "=r"(o2) : "0"(k));
  return o2 + n;
}

static volatile int vseed = 3;

__attribute__((noinline)) long long runtime64(long long v, int n)
{
  long long o2;
  asm volatile("" : "=r"(o2) : "0"(v));
  return o2 + n;
}

int main(void)
{
  long long v = (long long)vseed + 0x100000000LL;

  printf("%lld\n", f(5, 0));
  printf("%lld\n", f(7, 1));
  printf("%lld\n", g(1));
  printf("%lld\n", neg(1));
  printf("%llu\n", uns(1));
  printf("%d\n", w32(2));
  printf("%lld\n", runtime64(v, 1));
  return 0;
}
