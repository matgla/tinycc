#include <stdio.h>

/* The report's exact reproducer: one pointer assignment, two stores
 * through it.  ssa:dce's hole is fixed by this change, but
 * ssa:ptr_store_dse drops the first store first (separate report,
 * docs/bugs/ptr-store-dse-misses-read-of-addrtaken-param.md), so this
 * still prints 304 at -O1/-O2/-Os until that pass is fixed. */
__attribute__((noinline)) int ra(int q, int a, int b)
{
  int *p = &q;
  *p = a;
  int y = q + 3;
  *p = b;
  return y * 100 + q;
}
int main(void)
{
  printf("%d\n", ra(0, 3, 4));
  return 0;
}
