/* struct_copy_roundtrip_elim removes `B = A; L: A = B` although `goto *p` enters at L. */
#include <stdio.h>
#include <string.h>
struct S { int x[24]; };
__attribute__((noinline)) int f(int v, int n)
{
  struct S b, a;
  int acc = 0, k = 0;
  void *tab[2];
  tab[0] = &&L;
  tab[1] = &&E;
  for (int i = 0; i < 24; i++) a.x[i] = v + i;
  memcpy(&b, &a, sizeof a);
L:
  memcpy(&a, &b, sizeof a);
  acc += a.x[2] * 10;
  a.x[2] += 100;
  if (k < n) { k++; goto *tab[0]; }
E:
  return acc;
}
int main(void)
{
  printf("%d\n", f(5, 2));
  return 0;
}
