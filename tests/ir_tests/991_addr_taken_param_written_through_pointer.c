/* A parameter whose address is taken changes through a store via that pointer
 * or a call given it -- no definition under the parameter's name.  The batch b1
 * fixes for ssa:reassoc (991_reassoc_param_redefined), the MUL+ADD -> MLA fusion
 * (991_mla_fuse_redefined_param) and ssa:narrow narrow_mull_lo
 * (991_narrow_mull_redefined_operand) counted only such definitions, so each
 * still read the new value here: 115 400 507 401 at -O1 (f3 f4 f5 at -O2/-Os
 * too) instead of 16 106 17 13. */
#include <stdio.h>

__attribute__((noinline)) void wr(int *p, int c)
{
  if (c)
    *p = 100;
}

/* ssa:reassoc: t + 5 must not become x + 15 */
__attribute__((noinline)) int f1(int x, int c)
{
  int *p = &x;
  int t = x + 10;
  if (c)
    *p = 100;
  return t + 5;
}

/* MLA: the MUL reads x before the call */
__attribute__((noinline)) int f3(int x, int c)
{
  int t = x * 3;
  wr(&x, c);
  return t + x;
}

__attribute__((noinline)) int f4(int x, int c, int y)
{
  int t = x * y;
  wr(&x, c);
  return t + 7;
}

/* narrow_mull_lo: the 32-bit MUL must not move past the call */
__attribute__((noinline)) unsigned f5(unsigned x, int c, unsigned y)
{
  unsigned long long t = (unsigned long long)x * y;
  wr((int *)&x, c);
  return (unsigned)t + 1;
}

int main(void)
{
  printf("%d %d %d %u\n", f1(1, 1), f3(2, 1), f4(2, 1, 5), f5(3, 1, 4));
  printf("%d %d %d %u\n", f1(1, 0), f3(2, 0), f4(2, 0, 5), f5(3, 0, 4));
  return 0;
}
