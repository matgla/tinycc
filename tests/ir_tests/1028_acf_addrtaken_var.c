#include <stdio.h>

__attribute__((noinline)) static int *hide_ptr(int *p) { return p; }
__attribute__((noinline)) static signed char *hide_sc(signed char *p) { return p; }

__attribute__((noinline)) static int test_acf_param_addrtaken(int x)
{
  int y = 5;
  int *q = hide_ptr(&y);
  *q = 99;
  *(&x) = y;
  return x;
}

__attribute__((noinline)) static int test_acf_param_narrow(int x)
{
  signed char y = 300;
  signed char *q = hide_sc(&y);
  (void)q;
  *(&x) = y;
  return x;
}

__attribute__((noinline)) static int test_acf_local_addrtaken(void)
{
  int x = 0;
  int y = 5;
  int *q = hide_ptr(&y);
  *q = 99;
  *(&x) = y;
  return x;
}

int main(void)
{
  printf("%d %d %d\n", test_acf_param_addrtaken(0), test_acf_param_narrow(0), test_acf_local_addrtaken());
  return 0;
}
