/*
 *  TCC IR tests - __builtin_prefetch of a pointer parameter passed on the stack
 *
 *  Pass: Thumb code generation (tcc_gen_machine_prefetch_mop).
 *  At -O0 the fifth and later pointer parameters stay in the caller's
 *  argument area and reach the PLD as MACH_OP_PARAM_STACK, which had no case:
 *  "unsupported operand type for __builtin_prefetch".  The pointer is now
 *  loaded into a register first.  The result of the program is unchanged by
 *  the hint.
 */

#include <stdio.h>

__attribute__((noinline)) int f(int *a, int *b, int *c, int *d, int *e, int n)
{
  int s = 0;
  for (int x = 0; x < n; x++)
  {
    __builtin_prefetch(e, 1);
    s += a[x] + b[x] + c[x] + d[x] + e[x];
  }
  return s;
}

__attribute__((noinline)) int g(int *a, int *b, int *c, int *d, int *e, int *h, int n)
{
  int s = 0;
  for (int x = 0; x < n; x++)
  {
    __builtin_prefetch(h);
    __builtin_prefetch(e + x, 0, 1);
    s += a[x] * h[x] + e[x] - b[x] + c[x] - d[x];
  }
  return s;
}

int main(void)
{
  int v[6][4];
  for (int k = 0; k < 6; k++)
    for (int i = 0; i < 4; i++)
      v[k][i] = k * i + 1;
  printf("%d\n", f(v[0], v[1], v[2], v[3], v[4], 4));
  printf("%d\n", g(v[0], v[1], v[2], v[3], v[4], v[5], 4));
  return 0;
}
