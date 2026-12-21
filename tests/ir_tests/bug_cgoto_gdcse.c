/* global_deref_cse materialises a global read in front of a label that only `goto *p` reaches. */
#include <stdio.h>
#define NI __attribute__((noinline))
int g;
NI int f(int x, int sel)
{
  static void *tab[1] = {&&L0};
  int r;
  if (sel) goto *tab[0];
  r = x;
  goto out;
L0:
  r = (g >> 3) + (g & 7) + x;
  goto out;
out:
  return r;
}
int main(void)
{
  g = 0x5a;
  printf("%d\n", f(1, 1));
  printf("%d\n", f(1, 0));
  g = 0x7f;
  printf("%d\n", f(2, 1));
  printf("%d\n", f(2, 0));
  return 0;
}
