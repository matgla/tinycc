#include <stdio.h>
#include <stdint.h>

signed char g_and[4];
int g_sub[4];
int g_alias[4];
int g_param[4];

__attribute__((noinline)) void f_and(int n)
{
  int a[n];
  g_and[(uintptr_t)a & 3] = 5;
}

__attribute__((noinline)) void f_sub(int n)
{
  signed char a[n];
  *(g_sub + ((a + 2) - a)) = 6;
}

__attribute__((noinline)) void f_alias(int n)
{
  signed char a[n];
  signed char *p = a;
  *(g_alias + ((a + 2) - p)) = 7;
}

__attribute__((noinline)) void f_param(int n, int i)
{
  signed char a[n];
  g_param[i] = 8;
}

int main(void)
{
  f_and(4);
  f_sub(4);
  f_alias(4);
  f_param(4, 1);
  printf("%d %d %d %d\n", g_and[0], g_sub[2], g_alias[2], g_param[1]);
  return 0;
}
