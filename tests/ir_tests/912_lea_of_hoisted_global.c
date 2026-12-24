/* global_base_share re-bases `G = 8; H = 2` onto one LEA of &G, and
 * global_addr_hoist then replaces the LEA's symbol with the vreg holding &G.
 * LEA of a vreg is its value: x86_64 took the address of the vreg's spill
 * slot, so s_xor got a pointer into main's frame (-O2 crash). */
#include <stdio.h>
int G, H;
__attribute__((noinline)) int s_add(int *p, int v) { return *p + v; }
__attribute__((noinline)) int s_mul(int *p, int v) { return *p * v; }
int main(void)
{
  G = 1; printf("a %d\n", s_mul(&G, 5));
  G = 8; H = 2; printf("b %d %d\n", s_add(&G, 5), H);
  return 0;
}
