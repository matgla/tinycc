#include <stdio.h>
__attribute__((noinline)) int f(int n, int m)
{
  int a[2];
  a[0] = 0;
  a[1] = n;
  int s = 0, k = 0;
L0:
  s += a[0] * 3 + 1;
L1:
  k++;
  if (k < m && (k & 1))
    goto L0;
  a[0] = k + 5;
  if (k < 20)
    goto L1;
  return s + a[1];
}
struct S
{
  int v;
  int w;
};
__attribute__((noinline)) int g(int n, int m)
{
  struct S s0;
  s0.v = 0;
  s0.w = n;
  int s = 0, k = 0;
L0:
  s += s0.v * 3 + 1;
L1:
  k++;
  if (k < m && (k & 1))
    goto L0;
  s0.v = k + 5;
  if (k < 20)
    goto L1;
  return s + s0.w;
}
/* Single back-edge: the read is earlier in the same loop body, so the
 * store is loop-carried live through that one edge. */
__attribute__((noinline)) int h(int n)
{
  int a[2];
  a[0] = 1;
  a[1] = n;
  int s = 0;
  for (int k = 0; k < 5; k++)
  {
    s += a[0];
    a[0] = k + 10;
  }
  return s + a[1];
}
int main(void)
{
  printf("%d\n", f(3, 100));
  printf("%d\n", f(4, 7));
  printf("%d\n", f(1, 0));
  printf("%d\n", g(3, 100));
  printf("%d\n", g(4, 7));
  printf("%d\n", g(1, 0));
  printf("%d\n", h(7));
  return 0;
}
