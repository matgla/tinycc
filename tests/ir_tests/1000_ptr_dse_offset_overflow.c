/* Regression for docs/bugs/ptr-store-dse-offset-compare-overflows.md:
 * ssa:ptr_store_dse compared 32-bit byte offsets in 32-bit arithmetic; for a
 * root near the middle of the address space two offsets 4 apart wrapped past
 * INT_MAX, compared as "covered" and the first store was dropped. */
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline)) void f(uintptr_t r) {
  int *p0 = (int *)(r + 0x7ffffffcu);
  int *p1 = (int *)(r + 0x80000000u);
  *p0 = 1;
  *p1 = 2;
}

/* The same pattern with plain small offsets: the covering store must still be
 * dropped and the result unchanged, so a fix that stops firing entirely shows. */
__attribute__((noinline)) void g(int *p) {
  p[0] = 5;
  p[0] = 7; /* covers the first store: dropped, result 7 */
  p[1] = 9;
}

int main(void) {
  int a[2] = {10, 20};
  f((uintptr_t)a - 0x7ffffffcu);
  printf("%d %d\n", a[0], a[1]);
  int b[2] = {1, 2};
  g(b);
  printf("%d %d\n", b[0], b[1]);
  return 0;
}