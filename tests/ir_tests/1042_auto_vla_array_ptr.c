#include <stdio.h>

__attribute__((noinline)) static int f_decay_1d(int n)
{
  int v[n];
  for (int i = 0; i < n; i++)
    v[i] = i * i;
  __auto_type p = v;
  return p[n - 1] + ((int)sizeof(p) == (int)sizeof(int *) ? 0 : 1000);
}

__attribute__((noinline)) static int f_decay_2d(int rows, int cols)
{
  int m[rows][cols];
  for (int i = 0; i < rows; i++)
    for (int j = 0; j < cols; j++)
      m[i][j] = i * 10 + j;
  __auto_type pm = m;
  int elem_sz = (int)(sizeof(*pm) / sizeof(int));
  return pm[rows - 1][cols - 1] + elem_sz * 100;
}

__attribute__((noinline)) static int f_decay_const(int n)
{
  const int v[n] __attribute__((unused));
  /* Check qualified element type decay works cleanly without error */
  int a[n];
  for (int i = 0; i < n; i++)
    a[i] = i + 3;
  const __auto_type p = a;
  return p[n - 1];
}

__attribute__((noinline)) static int f_ptr_sizeof(int n)
{
  int v[n];
  v[0] = 42;
  __auto_type q = &v;
  return (int)(sizeof(*q) / sizeof(int)) + v[0];
}

int main(void)
{
  printf("1d: %d\n", f_decay_1d(5));
  printf("2d: %d\n", f_decay_2d(3, 4));
  printf("const: %d\n", f_decay_const(4));
  printf("sizeof: %d\n", f_ptr_sizeof(7));
  return 0;
}
