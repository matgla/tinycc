#include <stdio.h>

/* add_reassoc must not rewrite `(y) + 1` to `x + 4` across a join that a
 * computed goto (goto *p) enters: the label has a predecessor (the IJUMP)
 * that never computes y, so the linear def of y does not reach the use.
 * docs/bugs/add-reassoc-across-computed-goto-join.md (both reproducers). */
__attribute__((noinline)) int f(int a, int b, int x) {
  int r = a < b;
  static const void *tab[] = {&&L};
  int y = 0;
  if (x) goto *tab[0];
  y = x * 7 + 3;
L:
  if (r) return y + 1;
  return y;
}

__attribute__((noinline)) int g(int a, int b, int x) {
  static const void *tab[] = {&&L};
  int y = 0;
  int r = 1;
  if (x == 2) goto *tab[0];
  r = a < b;
  y = x * 7 + 3;
L:
  if (r) return y + 1;
  return y;
}

/* The same ADD chain without a computed goto: the def reaches the use on
 * every path, so add_reassoc must still fire here (a too-broad fix shows). */
__attribute__((noinline)) int h(int a, int b, int x) {
  int r = a < b;
  int y = 0;
  if (x) y = x * 7 + 3;
  if (r) return y + 1;
  return y;
}

int main(void) {
  printf("%d\n", f(1, 2, 1));
  printf("%d\n", f(2, 1, 1));
  printf("%d\n", g(1, 2, 2));
  printf("%d\n", g(1, 2, 1));
  printf("%d\n", g(2, 1, 1));
  printf("%d\n", h(1, 2, 1));
  printf("%d\n", h(2, 1, 1));
  return 0;
}