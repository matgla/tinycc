#include <stdio.h>

/* The report's exact reproducer: one pointer assignment, two stores
 * through it.  Both store-DSE passes must keep the first store live
 * across the plain read of the address-taken parameter. */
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
