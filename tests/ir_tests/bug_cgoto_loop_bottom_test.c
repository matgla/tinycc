/* ssa:loop_bottom_test leaves a `&&label` that names the back-edge JUMP on the tail JUMPIF, behind the tail CMP. */
#include <stdio.h>

__attribute__((noinline)) int f(int *q, int *end, int v, int k)
{
  void *tab[2];
  tab[0] = &&again;
  tab[1] = &&out;
  if (k == 2)
    goto *tab[1];
  if (k == 1)
    goto *tab[0];
  while (q != end)
  {
    *q = v;
    q += 1;
  again:;
  }
  return 0;
out:
  return -1;
}

int main(void)
{
  int a[4] = {0, 0, 0, 0};
  printf("%d\n", f(a, a + 4, 7, 0));
  printf("%d\n", a[3]);
  printf("%d\n", f(a, a + 4, 9, 1));
  printf("%d\n", a[3]);
  return 0;
}
