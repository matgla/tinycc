#include <stdio.h>

/* Address-taken parameter read (by its plain vreg) between two stores
 * through &param: the first store is live for that read, so dropping it
 * changes the result.  The address is re-taken before the second store,
 * so the two stores go through different pointer vregs: ssa:ptr_store_dse
 * (same hole, separate report) does not track them, leaving ssa:dce --
 * the pass this test locks -- as the one that must keep the first store. */
__attribute__((noinline)) int ra(int q, int a, int b)
{
  int *p = &q;
  *p = a;
  int y = q + 3;
  p = &q;
  *p = b;
  return y * 100 + q;
}

/* Same shape on a local instead of a parameter. */
__attribute__((noinline)) int lc(int a, int b)
{
  int q = 0;
  int *p = &q;
  *p = a;
  int y = q + 3;
  *p = b;
  return y * 100 + q;
}

/* No read between the stores: the first store is genuinely dead. */
__attribute__((noinline)) int ra_noread(int q, int a, int b)
{
  int *p = &q;
  *p = a;
  *p = b;
  return q * 100 + q;
}

/* Read only after the second store: the first store is genuinely dead. */
__attribute__((noinline)) int ra_after(int q, int a, int b)
{
  int *p = &q;
  *p = a;
  *p = b;
  return q * 100 + q;
}

int main(void)
{
  printf("%d\n", ra(0, 3, 4));
  printf("%d\n", lc(3, 4));
  printf("%d\n", ra_noread(0, 3, 4));
  printf("%d\n", ra_after(0, 3, 4));
  return 0;
}
