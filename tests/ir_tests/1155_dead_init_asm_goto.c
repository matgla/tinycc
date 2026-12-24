#include <stdio.h>
int g;
__attribute__((noinline)) void set(int *p) { p[0] = 1; }
__attribute__((noinline)) void f(int n, int v)
{
  int x[1];
  x[0] = v;
#ifdef __TINYC__
  asm goto("cmp %0, #0\n\tbne %l1" : : "r"(n) : "cc" : out);
#else
  if (n) goto out;
#endif
  set(x);
out:
  g = x[0];
}
__attribute__((noinline)) void f_plain(int v)
{
  int x[1];
  x[0] = v;
  set(x);
  g = x[0];
}
int main(void)
{
  f(1, 42);
  printf("%d\n", g);
  f(0, 42);
  printf("%d\n", g);
  f_plain(7);
  printf("%d\n", g);
  return 0;
}
