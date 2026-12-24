/* Loops beside computed gotos: a label between a counter's init and its loop, in the
 * body, on the step and around a nest.  An unroller that took any of them for a
 * plain counted loop would lose the second way in. */
#include <stdio.h>
int a[8], hits;
/* the label sits between the counter's init and the loop: the second entry finds i == 4 */
__attribute__((noinline)) int between(int n)
{
  static void *tab[] = {&&again, &&done};
  int s = 0, i = 0;
again:
  hits++;
  for (; i < 4; i++) a[i] += hits;
  s++;
  if (s < n) goto *tab[0];
  goto *tab[1];
done:
  return s * 10 + i;
}
/* a label inside the body */
__attribute__((noinline)) int inside(int n)
{
  static void *tab[] = {&&in, &&out};
  int s = 0, i = 2, k = 0;
  if (n & 1) goto *tab[0];
  for (i = 0; i < 4; i++) {
    s += 100;
in:
    s += i;
  }
  if (++k < n) { i = 1; goto *tab[0]; }
  goto *tab[1];
out:
  return s;
}
/* a label on the step, reached by a computed continue */
__attribute__((noinline)) int step(int m)
{
  static void *tab[] = {&&next, &&body};
  int s = 0;
  for (int i = 0; i < 6; i++) {
    goto *tab[(m >> i) & 1];
body:
    s += 1 << i;
next:;
  }
  return s;
}
/* nested, with the label behind the loop and one in front of it */
__attribute__((noinline)) int around(int n)
{
  static void *tab[] = {&&top, &&end};
  int s = 0, r = 0;
top:
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) s += a[i] * j + r;
end:
  if (++r < n) goto *tab[r & 1];
  if (r < n + 2) goto *tab[0];
  return s;
}
/* between(), with the test at the bottom and in a while */
__attribute__((noinline)) int between_do(int n)
{
  static void *tab[] = {&&again, &&done};
  int s = 0, i = 0;
again:
  hits++;
  do a[i & 7] += hits; while (++i < 4);
  s++;
  if (s < n) goto *tab[0];
  goto *tab[1];
done:
  return s * 10 + i;
}
__attribute__((noinline)) int between_while(int n)
{
  static void *tab[] = {&&again, &&done};
  int s = 0, i = 1;
again:
  hits++;
  while (i != 5) { a[i & 7] += hits; i += 2; }
  s++;
  if (s < n) goto *tab[0];
  goto *tab[1];
done:
  return s * 10 + i;
}
int main(void)
{
  int x = between(3); printf("%d %d %d\n", x, a[0], a[3]);
  x = between(1); printf("%d %d %d\n", x, a[0], a[3]);
  printf("%d %d %d\n", inside(1), inside(2), inside(4));
  printf("%d %d\n", step(0x2d), step(0x3f));
  printf("%d %d\n", around(2), around(5));
  x = between_do(3); printf("%d %d %d %d\n", x, a[0], a[3], a[5]);
  x = between_while(3); printf("%d %d %d %d\n", x, a[1], a[3], a[5]);
  return 0;
}
