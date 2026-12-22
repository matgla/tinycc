#include <stdio.h>

__attribute__((noinline)) int g(int i, int j, int v)
{
  int arr[4] = {1, 2, 3, 4};
  int a = 1;
  int *p = (int *)((char *)&a + i * j);
  int t = arr[2];
  *p = v + t;
  int u = arr[3];
  return a * 100 + u + arr[0];
}

int g_inline(int i, int j, int v)
{
  int arr[4] = {1, 2, 3, 4};
  int a = 1;
  int *p = (int *)((char *)&a + i * j);
  int t = arr[2];
  *p = v + t;
  int u = arr[3];
  return a * 100 + u + arr[0];
}

struct pair {
  int a;
  int b;
};

__attribute__((noinline)) int f(int i, int j, int v)
{
  int arr[4] = {1, 2, 3, 4};
  struct pair s = {1, 4};
  int *p = (int *)((char *)&s.a + i * j);
  int t = arr[2];
  *p = v + t;
  int u = arr[3];
  return s.a * 100 + u + arr[0];
}

int main(void)
{
  printf("%d %d %d\n", g(0, 9, 5), g_inline(0, 9, 5), f(0, 9, 5));
  return 0;
}
