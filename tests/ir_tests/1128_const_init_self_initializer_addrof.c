#include <stdio.h>

typedef int v4 __attribute__((vector_size(16)));

__attribute__((noinline)) int array_case(int x)
{
  int *p = 0;
  int a[4] __attribute__((aligned(16))) = { (p = &a[0], 1), 2, 3, 4 };
  *p = x;
  v4 r = *(v4 *)a + *(v4 *)a;
  return r[0] + r[1] + r[2] + r[3];
}

__attribute__((noinline)) int vector_case(int x)
{
  int *p = 0;
  v4 a __attribute__((aligned(16))) = { (p = &a[0], 1), 2, 3, 4 };
  *p = x;
  v4 r = a + a;
  return r[0] + r[1] + r[2] + r[3];
}

int main(void)
{
  printf("array=%d vector=%d\n", array_case(50), vector_case(50));
  return 0;
}
