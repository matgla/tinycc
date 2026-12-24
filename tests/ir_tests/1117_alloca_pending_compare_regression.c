/* Regression for __builtin_alloca with pending comparison/logical sizes.
 * The file-scope assertion also checks the unevaluated (_Generic) result type. */
#include <stdio.h>

_Static_assert(_Generic(__builtin_alloca(1), void *: 1, default: 0),
               "alloca must be void*");

__attribute__((noinline)) int lt(int a, int b)
{
  volatile char *p = __builtin_alloca(a < b);
  p[0] = 42;
  return p[0];
}

__attribute__((noinline)) int gt(int a, int b)
{
  volatile char *p = __builtin_alloca(a > b);
  p[0] = 43;
  return p[0];
}

__attribute__((noinline)) int le(int a, int b)
{
  volatile char *p = __builtin_alloca(a <= b);
  p[0] = 44;
  return p[0];
}

__attribute__((noinline)) int eq(int a, int b)
{
  volatile char *p = __builtin_alloca(a == b);
  p[0] = 45;
  return p[0];
}

__attribute__((noinline)) int and_exact(int a, int b)
{
  volatile char *p = __builtin_alloca(a && b);
  p[0] = 46;
  return p[0];
}

__attribute__((noinline)) int and_large_first(int a, int b)
{
  volatile char *p = __builtin_alloca(a && b);
  p[0] = 47;
  return p[0];
}

__attribute__((noinline)) int or_large_first(int a, int b)
{
  volatile char *p = __builtin_alloca(a || b);
  p[0] = 48;
  return p[0];
}

int main(void)
{
  printf("%d %d %d %d %d %d %d\n",
         lt(100000000, 200000000),
         gt(200000000, 100000000),
         le(100000000, 100000000),
         eq(100000000, 100000000),
         and_exact(1, 100000000),
         and_large_first(100000000, 1),
         or_large_first(100000000, 0));
  return 0;
}
