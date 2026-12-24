/* ssa:gvn numbered `p OP k` of an address-taken parameter in the block-local
 * cache and only killed entries on stores that had an lvalue source, so the
 * store `*q = 55` (no lvalue source in the entry) left the entry alive and the
 * second `p ^ k` was rewritten as a copy of the first one (docs/bugs/
 * gvn-local-cache-keeps-address-taken-param-over-store.md).  The store goes
 * through the pointer, so the parameter's value changed; the copy was wrong
 * code at -O1, -O2 and -Os. */
#include <stdio.h>

#define N __attribute__((noinline))

static int gv;
static int *gp;

/* The report's reproducer: XOR of an address-taken parameter, store through
 * the pointer in between.  h(3,2): a = 3^2 = 1, p becomes 55, b = 55^2 = 53
 * -> 1*1000 + 53 = 1053. */
N int h(int p, int k)
{
  int *q = &p;
  int a = p ^ k;
  *q = 55;
  int b = p ^ k;
  return a * 1000 + b;
}

/* The same shape with a multiply: g(3,2): a = 6, p becomes 9, b = 18
 * -> 6018. */
N int g(int p, int k)
{
  int *q = &p;
  int a = p * k;
  *q = 9;
  int b = p * k;
  return a * 1000 + b;
}

/* The report's call form: the address escapes through a global pointer and a
 * visible store through that pointer rewrites the parameter (the call alone
 * would flush the local cache).  f(1,2): a = 3, p becomes 100, b = 102
 * -> 3102. */
N int f(int p, int k)
{
  gp = &p;
  int a = p + k;
  *gp = 100;
  int b = p + k;
  return a * 1000 + b;
}

/* A stable parameter (address never taken) with an unrelated global store in
 * between: the entry must survive and the second expression still CSEs to the
 * first.  keep(3,2): 1*1000 + 1 = 1001. */
N int keep(int p, int k)
{
  int a = p ^ k;
  gv = 5;
  int b = p ^ k;
  return a * 1000 + b;
}

/* Address-taken parameter, but both reads happen before any write: the CSE is
 * correct and must still happen.  clean(3,2): 1*1000 + 1 = 1001. */
N int clean(int p, int k)
{
  int *q = &p;
  int a = p ^ k;
  int b = p ^ k;
  *q = 55;
  return a * 1000 + b;
}

int main(void)
{
  printf("h %d\n", h(3, 2));
  printf("g %d\n", g(3, 2));
  printf("f %d\n", f(1, 2));
  printf("keep %d\n", keep(3, 2));
  printf("clean %d\n", clean(3, 2));
  return 0;
}