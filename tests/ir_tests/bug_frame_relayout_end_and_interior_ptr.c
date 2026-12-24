/* Frame sizing and relayout must keep the whole array even when operands name
 * only its one-past-the-end address (&stack[4]) or an interior element (a + 9):
 * compute_min_stack_ref and post-relayout compute_stack_layout used to raise
 * loc above the unreferenced low elements, and frame_build_segments ignored
 * offset 0. */
#include <stdio.h>

__attribute__((noinline)) int id(int x)
{
  volatile int t[8];
  for (int i = 0; i < 8; i++)
    t[i] = 0;
  return x + t[x];
}

__attribute__((noinline)) int end_ptr(int n)
{
  int stack[4], *sp = &stack[4];
  while (n)
    *--sp = id(n--);
  return sp[0] + sp[1] * 10 + sp[2] * 100 + sp[3] * 1000;
}

__attribute__((noinline)) void clob(int n)
{
  volatile int x[24];
  for (int i = 0; i < 24; i++)
    x[i] = n + i;
}

__attribute__((noinline)) int interior_ptr(int n, int k)
{
  int a[10];
  a[9] = k;
  int *p = a + 9;
  while (n--)
    *--p = n + k;
  clob(k);
  int s = 0;
  for (int i = 0; i < 10; i++)
  {
    s = s * 3 + *p;
    if (i < 9)
      p++;
  }
  return s;
}

int main(void)
{
  printf("%d %d\n", end_ptr(4), interior_ptr(9, 5));
  return 0;
}
