#include <stdio.h>

/* docs/bugs/mla-fusion-mul-result-two-defs.md: the MUL result vreg has a
 * second definition (the other arm of the if/else); mla fusion must not fuse. */
__attribute__((noinline)) int g(int c, int a, int b, int x) {
  int t;
  if (c) t = x * 7 + a; else t = a * b;
  return t + x;
}

/* Neighbouring case the fix must keep: the MUL result has exactly one def,
 * so fusion here is still correct. */
__attribute__((noinline)) int h(int a, int b, int x) {
  int t = x * 7;
  return t + a + x;
}

int main(void) {
  printf("%d %d\n", g(1, 3, 4, 7), g(0, 3, 4, 7));
  printf("%d %d\n", g(1, -3, 4, 100), g(0, -3, 4, 100));
  printf("%d\n", h(3, 4, 7));
  return 0;
}