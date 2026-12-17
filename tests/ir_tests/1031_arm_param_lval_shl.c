#include <stdio.h>

int g[8];

__attribute__((noinline)) static int f_param_idx_deref(int *ip, int c)
{
  int *q = g + *ip;
  if (c)
    *ip = 7;
  return *q;
}

__attribute__((noinline)) static int f_param_base_deref(int *ip, int *base, int c)
{
  int *q = base + *ip;
  if (c)
    *ip = 7;
  return *q;
}

int main(void)
{
  for (int i = 0; i < 8; i++)
    g[i] = i * 10 + 1;
  int idx = 2;
  int idx2 = 2;
  printf("%d %d\n", f_param_idx_deref(&idx, 1), f_param_base_deref(&idx2, g, 1));
  return 0;
}
