/* ssa:loop_unroll fully unrolls a small constant-trip loop nested in another
 * one (the 4-trip k loop of a matrix multiply); 9 trips and more stay loops. */
#include <stdio.h>

int a[8][8], b[8][8];

__attribute__((noinline)) int matmul4(int iters)
{
  int checksum = 0;
  for (int n = 0; n < iters; n++)
  {
    checksum = 0;
    for (int row = 0; row < 4; row++)
      for (int col = 0; col < 4; col++)
      {
        int v = 0;
        for (int k = 0; k < 4; k++)
          v += a[row][k] * b[k][col];
        checksum += v * (row + 1) * (col + 2);
      }
  }
  return checksum;
}

__attribute__((noinline)) int nest8(int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    for (int k = 0; k < 8; k++)
      s += a[k][i & 7] ^ (k * i);
  return s;
}

__attribute__((noinline)) int nest9(int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    for (int k = 1; k <= 9; k++)
      s = (s * 3 + b[k & 7][i & 7] - k) & 0xffffff;
  return s;
}

__attribute__((noinline)) int nest_down(int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    for (int k = 6; k > 0; k -= 2)
      s += (i + k) * a[i & 7][k];
  return s;
}

__attribute__((noinline)) int iv_used_after(int n)
{
  int s = 0, k = 0;
  for (int i = 0; i < n; i++)
  {
    for (k = 0; k < 3; k++)
      s += b[i & 7][k];
    s += k;
  }
  return s;
}

int main(void)
{
  for (int i = 0; i < 8; i++)
    for (int j = 0; j < 8; j++)
    {
      a[i][j] = i * 3 + j + 1;
      b[i][j] = i + j * 2 + 5;
    }
  printf("%d %d\n", matmul4(1), matmul4(3));
  for (int n = 0; n < 12; n += 5)
    printf("%d %d %d %d %d\n", n, nest8(n), nest9(n), nest_down(n), iv_used_after(n));
  return 0;
}
