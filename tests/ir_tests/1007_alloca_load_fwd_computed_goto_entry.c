/* docs/bugs/alloca-load-fwd-computed-goto-entry.md:
 * alloca_load_fwd folded a VLA base slot into a vreg although a label that
 * only `goto *p` reaches sat between the SP_SAVE and the LOAD; the second
 * visit of the label saw the stale vreg instead of the reloaded base. */
#include <stdio.h>
__attribute__((noinline)) int f(int n, int c)
{
  int x = 5;
  int *pa = 0;
  void *volatile tbl[2];
  int r = 0, k = 0;
  tbl[0] = &&lab;
  tbl[1] = &&out;
  int a[n];
  {
lab:
    pa = a;
    r += (pa == &x) ? 100 : 1;
    if (k == 0) {
      k = 1;
      pa = &x;
      goto *tbl[0];
    }
  }
out:
  return r;
}

/* Neighbour: the same VLA base slot -> load shape in a function without a
 * computed goto must still be folded and stay correct. */
__attribute__((noinline)) int g(int n)
{
  int a[n];
  int *p = a;
  p[0] = 3;
  return p[0] + n;
}

int main(void)
{
  printf("%d\n", f(4, 0));
  printf("%d\n", g(2));
  return 0;
}