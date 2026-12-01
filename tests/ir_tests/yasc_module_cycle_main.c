/* yasc modules whose bodies import each other: yasc_cycle/cyc_a.yc and
 * yasc_cycle/cyc_b.yc (test_qemu.py test_yasc_module_cycle_run). */
#pragma yasc
import cyc_a *;
import cyc_b *;
#include <stdio.h>

int main(void)
{
  pair_t p = both(17, 5);
  printf("quot %d twice %d\n", quot(17, 5), twice(21));
  printf("both %d %d\n", p.q, p.r);
  return 0;
}
