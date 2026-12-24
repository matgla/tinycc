#include <stdio.h>

__attribute__((noinline)) int s(int a, int b, int c, int d, int e, int f)
{
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000;
}

__attribute__((noinline)) int w(int a, int b, int c, int d, int e, int f)
{
#ifdef __clang__
  return s(a, b, c, d, e, f);
#else
  __builtin_return(__builtin_apply((void (*)())s, __builtin_apply_args(), 8));
#endif
}

__attribute__((noinline)) int w_runtime(int a, int b, int c, int d, int e, int f, int n)
{
#ifdef __clang__
  return s(a, b, c, d, e, f);
#else
  __builtin_return(__builtin_apply((void (*)())s, __builtin_apply_args(), n));
#endif
}

int main(void)
{
  printf("%d\n", w(1, 2, 3, 4, 5, 6));
  printf("%d\n", w_runtime(1, 2, 3, 4, 5, 6, 8));
  return 0;
}
