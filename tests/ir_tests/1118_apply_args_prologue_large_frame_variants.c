/* Regression coverage for the apply-args prologue's large frame offsets. */
#include <stdio.h>
__attribute__((noinline)) int sum(int a, int b, int c, int d)
{ return a + b * 10 + c * 100 + d * 1000; }
__attribute__((noinline)) int fwd_4101(int a, int b, int c, int d)
{
#ifdef __clang__
  return sum(a, b, c, d);
#else
  volatile char buf[4101];
  buf[0] = 1;
  buf[4100] = 2;
  __builtin_return(__builtin_apply((void (*)())sum, __builtin_apply_args(), 16));
#endif
}
__attribute__((noinline)) int fwd_4040(int a, int b, int c, int d)
{
  volatile char buf[4040];
  buf[0] = 1;
  buf[4039] = 2;
  __builtin_return(__builtin_apply((void (*)())sum, __builtin_apply_args(), 16));
}
__attribute__((noinline)) int fwd_4072(int a, int b, int c, int d)
{
  volatile char buf[4072];
  buf[0] = 1;
  buf[4071] = 2;
  __builtin_return(__builtin_apply((void (*)())sum, __builtin_apply_args(), 16));
}
__attribute__((noinline)) int fwd_direct(int a, int b, int c, int d)
{
  return sum(a, b, c, d);
}
int main(void)
{
  printf("%d\n", fwd_4101(1, 2, 3, 4));
  printf("%d\n", fwd_4040(1, 2, 3, 4));
  printf("%d\n", fwd_4072(1, 2, 3, 4));
  printf("%d\n", fwd_direct(1, 2, 3, 4));
  return 0;
}
