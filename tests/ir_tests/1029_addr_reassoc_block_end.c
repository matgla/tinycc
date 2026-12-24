#include <stdio.h>

__attribute__((noinline)) static int f(int c, int *p, int x)
{
  int k2 = x + 2;
  int sum = 0;
  if (c)
  {
    sum = 100;
    goto L;
  }
  sum = 200;
  sum += p[x + 1];
L:
  sum += p[k2];
  return sum;
}

int main(void)
{
  int a[16];
  for (int i = 0; i < 16; i++)
    a[i] = i + 1;
  printf("%d %d\n", f(1, a, 2), f(0, a, 2));
  return 0;
}
