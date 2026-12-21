#include <stdio.h>

__attribute__((noinline)) double d(double a) { return a * 2.5; }
__attribute__((noinline)) int between(int x) { return x + 1; }
__attribute__((noinline)) double wd(double a)
{
  void *args = __builtin_apply_args();
  void *result = __builtin_apply((void (*)())d, args, 16);
  (void)between((int)a);
  __builtin_return(result);
}
__attribute__((noinline)) double wd_direct(double a)
{
  __builtin_return(__builtin_apply((void (*)())d, __builtin_apply_args(), 16));
}

__attribute__((noinline)) long long l(int a) { return a * 0x100000001ll + 0x300000000ll; }
__attribute__((noinline)) long long wl(int a)
{
  void *args = __builtin_apply_args();
  void *result = __builtin_apply((void (*)())l, args, 16);
  (void)between(a);
  __builtin_return(result);
}

__attribute__((noinline)) int i(int a) { return a * 7; }
__attribute__((noinline)) int wi(int a)
{
  void *args = __builtin_apply_args();
  void *result = __builtin_apply((void (*)())i, args, 16);
  (void)between(a);
  __builtin_return(result);
}

int main(void)
{
  printf("%f\n", wd(3.0));
  printf("%f\n", wd_direct(3.0));
  printf("%lld\n", wl(5));
  printf("%d\n", wi(5));
  return 0;
}
