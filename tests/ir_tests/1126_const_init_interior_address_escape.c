#include <stdio.h>

typedef int v4 __attribute__((vector_size(16)));

__attribute__((noinline)) void w(int *p, int x) { *p = x; }

__attribute__((noinline)) void add_first(int x)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  w(&a[0], x);
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("add0 %d %d %d %d\n", r[0], r[1], r[2], r[3]);
}

__attribute__((noinline)) void add_interior(int x)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  w(&a[1], x);
  v4 r = *(v4 *)a + *(v4 *)a;
  printf("add1 %d %d %d %d\n", r[0], r[1], r[2], r[3]);
}

__attribute__((noinline)) void multiply_first(int x)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  w(&a[0], x);
  v4 r = *(v4 *)a * 2;
  printf("mul0 %d %d %d %d\n", r[0], r[1], r[2], r[3]);
}

__attribute__((noinline)) void multiply_interior1(int x)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  w(&a[1], x);
  v4 r = *(v4 *)a * 2;
  printf("mul1 %d %d %d %d\n", r[0], r[1], r[2], r[3]);
}

__attribute__((noinline)) void multiply_interior2(int x)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  w(&a[2], x);
  v4 r = *(v4 *)a * 2;
  printf("mul2 %d %d %d %d\n", r[0], r[1], r[2], r[3]);
}

__attribute__((noinline)) void multiply_interior3(int x)
{
  int a[4] __attribute__((aligned(16))) = {1, 2, 3, 4};
  w(&a[3], x);
  v4 r = *(v4 *)a * 2;
  printf("mul3 %d %d %d %d\n", r[0], r[1], r[2], r[3]);
}

int main(void)
{
  add_first(50);
  add_interior(50);
  multiply_first(50);
  multiply_interior1(50);
  multiply_interior2(50);
  multiply_interior3(50);
  return 0;
}
