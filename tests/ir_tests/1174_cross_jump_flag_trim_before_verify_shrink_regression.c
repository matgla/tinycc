#include <stdio.h>
int g[3];
int g2[3];
__attribute__((noinline)) int f(int k, int x, int y)
{
  int d;
  switch (k)
  {
  case 1:
    d = x != 7 ? 1 : 0;
    g[0] = d;
    g[1] = 5;
    g[2] = 6;
    break;
  case 2:
    d = y != 7 ? 1 : 0;
    g[0] = d;
    g[1] = 5;
    g[2] = 6;
    break;
  default:
    return -1;
  }
  return g[0] + g[1] + g[2];
}
__attribute__((noinline)) void f2(int k, int x, int y)
{
  switch (k)
  {
  case 1:
    g2[0] = x != 7 ? 1 : 0;
    g2[1] = 5;
    g2[2] = 6;
    return;
  case 2:
    g2[0] = y != 7 ? 1 : 0;
    g2[1] = 5;
    g2[2] = 6;
    return;
  default:
    g2[0] = -1;
    return;
  }
}
/* Neighbouring correct case: both cases compare the same parameter, so the
 * CMPs verify and the shared tail may keep its producer. */
__attribute__((noinline)) int f3(int k, int x, int y)
{
  int d;
  switch (k)
  {
  case 1:
    d = x != 7 ? 1 : 0;
    g[0] = d;
    g[1] = 5;
    g[2] = 6;
    break;
  case 2:
    d = x != 7 ? 1 : 0;
    g[0] = d;
    g[1] = 5;
    g[2] = 6;
    break;
  default:
    return -1;
  }
  return g[0] + g[1] + g[2];
}
int main(void)
{
  int ks[4] = {1, 2, 1, 2};
  int xs[4] = {7, 3, 5, 7};
  int ys[4] = {1, 7, 7, 8};
  for (int i = 0; i < 4; i++)
  {
    g[0] = g[1] = g[2] = 0;
    int r = f(ks[i], xs[i], ys[i]);
    printf("%d %d %d %d\n", r, g[0], g[1], g[2]);
  }
  for (int i = 0; i < 4; i++)
  {
    g2[0] = g2[1] = g2[2] = 0;
    f2(ks[i], xs[i], ys[i]);
    printf("%d %d %d\n", g2[0], g2[1], g2[2]);
  }
  for (int i = 0; i < 4; i++)
  {
    g[0] = g[1] = g[2] = 0;
    int r = f3(ks[i], xs[i], ys[i]);
    printf("%d %d %d %d\n", r, g[0], g[1], g[2]);
  }
  return 0;
}
