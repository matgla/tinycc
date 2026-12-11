/* ssa:reassoc folds a constant chain onto a parameter that a store redefines
 * between the inner and the outer operation: `t = x + 10; x = 100; t + 5` must
 * still add 10 to the old x, not 10 to the new one.  reassoc_bin (and
 * reassoc_add_cancel, which reads its base the same way) took the base as it
 * was at the outer operation (-O1 and up gave 215 for f2(1, 1), 116 expected). */
#include <stdio.h>

__attribute__((noinline)) int f2(int x, int c)
{
  int t = x + 10;
  if (c)
    x = 100;
  int r = t + 5;
  return r + x;
}

__attribute__((noinline)) int f3(int x, int c)
{
  int a = x + 3;
  int b = x - 3;
  if (c)
    x = 7;
  return a + b + x;
}

__attribute__((noinline)) int f4(int x, int c)
{
  int t = x - 4;
  if (c)
    x = 50;
  return (t - 6) - x;
}

int main(void)
{
  printf("%d %d\n", f2(1, 0), f2(1, 1));
  printf("%d %d\n", f3(1, 0), f3(1, 1));
  printf("%d %d\n", f4(1, 0), f4(1, 1));
  return 0;
}
