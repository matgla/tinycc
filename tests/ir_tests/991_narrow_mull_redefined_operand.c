#include <stdio.h>
typedef long long s64;
typedef unsigned long long u64;

__attribute__((noinline)) unsigned k1(int a, int b)
{
  s64 s = (s64)a * (s64)b;
  a ^= b;
  return (unsigned)(int)s + (unsigned)a;
}

__attribute__((noinline)) unsigned k2(unsigned a, unsigned b)
{
  u64 s = (u64)a * (u64)b;
  b += 3;
  a = a * 5 + b;
  return (unsigned)s ^ a;
}

__attribute__((noinline)) int k3(int a, int b, int n)
{
  s64 s = 1;
  for (int i = 0; i < n; i++)
  {
    s = (s64)a * (s64)(int)s;
    a ^= b;
    s += i;
  }
  return (int)s;
}

__attribute__((noinline)) unsigned k4(int a, int b)
{
  s64 s = (s64)a * (s64)b;
  return (unsigned)(int)s;
}

/* The product before a loop, its truncation inside, the factor redefined at the
 * end of the body: the redefinition reaches the truncation only round the back
 * edge, after it in the instruction order. */
__attribute__((noinline)) unsigned k5(unsigned a, unsigned b, int n)
{
  u64 t = (u64)a * b;
  unsigned s = 0;
  for (int i = 0; i < n; i++)
  {
    s += (unsigned)t;
    a = a + 7;
  }
  return s + a;
}

int main(void)
{
  printf("%u\n", k1(3, -5));
  printf("%u\n", k1(7, 2));
  printf("%u\n", k2(1000003u, 77u));
  printf("%d\n", k3(3, 5, 4));
  printf("%u\n", k4(-9, 11));
  printf("%u\n", k5(3, 5, 4));
  return 0;
}
