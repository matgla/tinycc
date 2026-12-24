#include <stdio.h>

int g_do = 4;
__attribute__((noinline)) int f_do(int n, int c, int i)
{
  int a = g_do ^ 5;
  do {
    int b = g_do ^ 5;
    if (a == b) c++;
    g_do += 3;
  } while (++i < n);
  return c;
}

int g_while = 4;
__attribute__((noinline)) int f_while(int n, int c, int i)
{
  int a = g_while ^ 5;
  while (i < n) {
    int b = g_while ^ 5;
    if (a == b) c++;
    g_while += 3;
    i++;
  }
  return c;
}

int g_for = 4;
__attribute__((noinline)) int f_for(int n, int c, int i)
{
  int a = g_for ^ 5;
  for (; i < n; i++) {
    int b = g_for ^ 5;
    if (a == b) c++;
    g_for += 3;
  }
  return c;
}

int g_zero = 5;
__attribute__((noinline)) int f_zero(int n, int c, int i)
{
  int a = g_zero ^ 5;
  if (a == 0) c++;
  do {
    int b = g_zero ^ 5;
    if (b == 0) c++;
    g_zero += 3;
  } while (++i < n);
  return c;
}

int main(void)
{
  printf("%d\n", f_do(5, 0, 0));
  printf("%d\n", f_while(5, 0, 0));
  printf("%d\n", f_for(5, 0, 0));
  printf("%d\n", f_zero(5, 0, 0));
  return 0;
}
