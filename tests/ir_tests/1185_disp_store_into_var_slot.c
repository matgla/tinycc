#include <stdio.h>
__attribute__((noinline)) int disp_ptr_var(int *a, int *b)
{ int *x = a + 1; int **px = &x; *px = b; return a[1]; }
__attribute__((noinline)) int chain(int a)
{ int x = a + 1; int *px = &x; *px = 7; return a; }
__attribute__((noinline)) int idx(int *a, int i, int *b)
{ int *x = a + i; int **px = &x; *px = b; return a[i]; }
__attribute__((noinline)) int cond(int *a, int *b, int c)
{ int *x = a + 1; int **px = &x; if (c) *px = b; return a[1] + *x; }
int main(void)
{ int g[4] = {10, 20, 30, 40}; int z = 99;
  printf("%d ", disp_ptr_var(g, &z)); printf("%d ", chain(5)); printf("%d ", idx(g, 2, &z));
  printf("%d %d ", cond(g, &z, 0), cond(g, &z, 1)); printf("%d %d %d %d %d\n", g[0], g[1], g[2], g[3], z);
  return 0; }
