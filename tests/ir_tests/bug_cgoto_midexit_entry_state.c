/* ssa:loop_unroll_midexit takes constants from above a label that only `goto *p` reaches. */
#include <stdio.h>
#define NI __attribute__((noinline))
int gv;
NI int f(int c)
{
  int i, s = 0;
  void *t = &&L;
  if (c) { i = -3; goto *t; }
  i = 0;
L:
  gv = 7;
  for (;;) {
    s += 1;
    i++;
    if (i == 4) break;
    s ^= 2;
  }
  return s * 100 + gv;
}
int main(void)
{
  printf("%d %d\n", f(0), f(1));
  return 0;
}
