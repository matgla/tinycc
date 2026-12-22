#include <stdio.h>
volatile int zero;
__attribute__((noinline)) void set(int *p) { p[0] = 1; }
__attribute__((noinline)) int f_indexed(int n)
{
  int x[2] = {5, 6};
  x[0] = n;
  int t = x[zero];
  set(x);
  return t;
}
__attribute__((noinline)) int f_direct(int n)
{
  int x[2] = {5, 6};
  x[0] = n;
  int t = x[0];
  set(x);
  return t;
}
__attribute__((noinline)) int f_ptr(int n)
{
  int x[2] = {5, 6};
  x[0] = n;
  int *q = x;
  int t = q[zero];
  set(x);
  return t;
}
__attribute__((noinline)) int f_ptr_before(int n)
{
  int x[2] = {5, 6};
  int *q = x;
  x[0] = n;
  int t = q[zero];
  set(x);
  return t;
}
__attribute__((noinline)) int f_no_read(int n)
{
  int x[2] = {5, 6};
  x[0] = n;
  set(x);
  return x[0];
}
__attribute__((noinline)) int f_second(int n)
{
  int x[2] = {5, 6};
  x[1] = n;
  int t = x[zero + 1];
  set(x);
  return t;
}
int main(void)
{
  zero = 0;
  printf("%d %d %d %d %d %d\n", f_indexed(4), f_direct(7), f_ptr(9),
         f_ptr_before(13), f_no_read(3), f_second(11));
  return 0;
}
