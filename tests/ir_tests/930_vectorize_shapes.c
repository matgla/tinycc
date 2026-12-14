/* More loop shapes for the x86_64 vectorizer: a variable local to the
 * body, invariant address arithmetic recomputed in the body (cloned in
 * front of the vector loop), the rows of one array, more invariants than
 * argument registers, and a body-local variable that must not leak. */
#include <stdio.h>

/* matrix_mul with its k loop written out: the col loop vectorizes */
__attribute__((noinline)) int mm(int iterations)
{
  int a[4][4];
  int b[4][4];
  int checksum = 0;
  for (int row = 0; row < 4; row++)
    for (int col = 0; col < 4; col++)
    {
      a[row][col] = row * 3 + col + 1;
      b[row][col] = row + col * 2 + 5;
    }
  for (int n = 0; n < iterations; n++)
  {
    checksum = 0;
    for (int row = 0; row < 4; row++)
      for (int col = 0; col < 4; col++)
      {
        int value = a[row][0] * b[0][col] + a[row][1] * b[1][col] + a[row][2] * b[2][col] + a[row][3] * b[3][col];
        checksum += value * (row + 1) * (col + 2);
      }
  }
  return checksum;
}

/* rows of a 2-D array as bases, a row index invariant in the loop */
__attribute__((noinline)) void rows(int m[8][12], int r, int n)
{
  for (int i = 0; i < n; i++)
    m[r][i] = m[r - 1][i] + m[r + 1][i] * 2 + r;
}

/* six int invariants: two of them reach the vector loop on the stack */
__attribute__((noinline)) void many(int *d, const int *s, int k0, int k1, int k2, int k3, int k4, int k5, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] * k0 + k1 - (s[i] & k2) + (k3 ^ s[i]) + k4 * i + k5;
}

/* float invariants past xmm7 */
__attribute__((noinline)) void fmany(float *d, const float *s, float a0, float a1, float a2, float a3, float a4,
                                     float a5, float a6, float a7, float a8, float a9, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = ((s[i] * a0 + a1) * a2 - a3) * a4 + a5 * a6 - a7 + a8 * s[i] - a9;
}

/* a body-local temporary, then a store of it */
__attribute__((noinline)) int local_tmp(int *d, const int *s, int n)
{
  int t = 0, acc = 0;
  for (int i = 0; i < n; i++)
  {
    t = s[i] * 3;
    d[i] = t + 1;
  }
  for (int i = 0; i < n; i++)
    acc += d[i];
  return acc + t; /* t is read after the loop: that loop stays scalar */
}

/* the same array through two pointers, at a distance */
__attribute__((noinline)) void apart(int *d, const int *s, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] + 100;
}

static unsigned hash(const int *a, int n)
{
  unsigned h = 2166136261u;
  for (int i = 0; i < n; i++)
    h = (h ^ (unsigned)a[i]) * 16777619u;
  return h;
}

int main(void)
{
  printf("mm: %d %d\n", mm(1), mm(3));
  int m[8][12];
  for (int r = 0; r < 8; r++)
    for (int c = 0; c < 12; c++)
      m[r][c] = r * 12 + c;
  for (int n = 0; n <= 12; n += 3)
    rows(m, 1 + n % 6, n);
  printf("rows: %u\n", hash(&m[0][0], 96));
  int d[23], s[23];
  for (int i = 0; i < 23; i++)
    s[i] = i * 13 - 40;
  for (int n = 0; n <= 23; n += 5)
  {
    many(d, s, 3, -7, 0x55, 0x0f0, 11, 1000, n);
    printf("many %d: %u\n", n, hash(d, n));
  }
  float fd[19], fs[19];
  for (int i = 0; i < 19; i++)
    fs[i] = (float)i * 0.25f - 1.0f;
  fmany(fd, fs, 2.0f, 0.5f, 1.5f, 0.25f, -1.0f, 3.0f, 0.5f, 7.0f, 0.75f, -2.0f, 19);
  int fi[19];
  for (int i = 0; i < 19; i++)
    fi[i] = (int)(fd[i] * 64.0f);
  printf("fmany: %u\n", hash(fi, 19));
  printf("local: %d %d\n", local_tmp(d, s, 0), local_tmp(d, s, 23));
  int big[64];
  for (int i = 0; i < 64; i++)
    big[i] = i;
  apart(big + 32, big, 20);
  printf("apart: %u\n", hash(big, 64));
  apart(big, big + 2, 30);
  printf("apart2: %u\n", hash(big, 64));
  return 0;
}
