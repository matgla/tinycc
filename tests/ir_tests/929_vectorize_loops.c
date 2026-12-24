/* Loops the x86_64 vectorizer (opt/flat/loop/vectorize.c) runs as SSE2
 * loops in front of the scalar one: every trip count around the vector
 * width, overlapping and disjoint arrays, reductions, FP lanes. */
#include <stdio.h>

#define N 41

static unsigned hash_i(const int *a, int n)
{
  unsigned h = 2166136261u;
  for (int i = 0; i < n; i++)
    h = (h ^ (unsigned)a[i]) * 16777619u;
  return h;
}

static unsigned hash_f(const float *a, int n)
{
  unsigned h = 0;
  for (int i = 0; i < n; i++)
    h = h * 31 + (unsigned)(int)(a[i] * 8.0f);
  return h;
}

static unsigned hash_d(const double *a, int n)
{
  unsigned h = 0;
  for (int i = 0; i < n; i++)
    h = h * 31 + (unsigned)(long long)(a[i] * 16.0);
  return h;
}

__attribute__((noinline)) void add3(int *d, const int *x, const int *y, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = x[i] + y[i] * 3 - 7;
}

__attribute__((noinline)) void mix(unsigned *d, const unsigned *x, int k, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = ((x[i] << 3) ^ (x[i] >> 2)) & (unsigned)k | (unsigned)(i * 5);
}

__attribute__((noinline)) void sar(int *d, const int *x, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = (x[i] >> 3) + -x[i];
}

__attribute__((noinline)) int dot(const int *a, const int *b, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += a[i] * b[i];
  return s;
}

__attribute__((noinline)) int red_xor(const int *a, int n)
{
  int s = 0x5a5a;
  for (int i = 0; i < n; i++)
    s ^= a[i] + i;
  return s;
}

__attribute__((noinline)) int red_or(const int *a, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s |= a[i] << 1;
  return s;
}

__attribute__((noinline)) int red_and(const int *a, int n)
{
  int s = -1;
  for (int i = 0; i < n; i++)
    s &= a[i] | 0x100;
  return s;
}

__attribute__((noinline)) int red_mul(const int *a, int n)
{
  int s = 1;
  for (int i = 0; i < n; i++)
    s *= a[i] | 1;
  return s;
}

__attribute__((noinline)) void saxpy(float *y, const float *x, float a, int n)
{
  for (int i = 0; i < n; i++)
    y[i] = a * x[i] + y[i];
}

__attribute__((noinline)) void fdiv(float *y, const float *x, int n)
{
  for (int i = 0; i < n; i++)
    y[i] = -(x[i] / 4.0f) - (float)i;
}

__attribute__((noinline)) void ftoi(int *d, const float *x, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = (int)(x[i] * 2.5f);
}

__attribute__((noinline)) void dscale(double *d, const double *s, double k, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] * k - 1.5;
}

/* one element read every iteration (through the store's pointer: checked) */
__attribute__((noinline)) void scale_by_first(int *d, const int *s, const int *f, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] * f[0];
}

/* overlapping: must give the scalar result */
__attribute__((noinline)) void shift_down(int *d, int n)
{
  for (int i = 0; i < n - 1; i++)
    d[i] = d[i + 1];
}

__attribute__((noinline)) void shift_up(int *d, int n)
{
  for (int i = 1; i < n; i++)
    d[i] = d[i - 1] + 1;
}

/* in place: the same element read and written in one iteration */
__attribute__((noinline)) void inplace(int *d, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = d[i] * 2 + 1;
}

/* start and bound from variables, i from the middle */
__attribute__((noinline)) void range(int *d, int lo, int hi)
{
  for (int i = lo; i < hi; i++)
    d[i] = i * i;
}

/* a local array */
__attribute__((noinline)) int local_sum(int n)
{
  int t[64];
  for (int i = 0; i < 64; i++)
    t[i] = i * 3 + 1;
  int s = 0;
  for (int i = 0; i < n; i++)
    s += t[i];
  return s;
}

int main(void)
{
  int a[N], b[N], c[N];
  unsigned u[N], v[N];
  float fx[N], fy[N];
  double dx[N], dy[N];
  for (int i = 0; i < N; i++)
  {
    a[i] = i * 7 - 50;
    b[i] = 3 * i + 1;
    u[i] = 0x9e3779b9u * (unsigned)(i + 1);
    fx[i] = (float)i * 0.75f - 3.0f;
    dx[i] = i * 0.5 - 4.0;
  }
  for (int n = 0; n <= 10; n++)
  {
    for (int i = 0; i < N; i++)
      c[i] = -1;
    add3(c, a, b, n);
    printf("add3 %d: %u\n", n, hash_i(c, N));
    printf("dot %d: %d xor %d or %d and %d mul %d\n", n, dot(a, b, n), red_xor(a, n), red_or(a, n), red_and(b, n),
           red_mul(b, n));
  }
  add3(c, a, b, N);
  printf("add3: %u\n", hash_i(c, N));
  mix(v, u, 0x0ff0f0f0, N);
  printf("mix: %u\n", hash_i((int *)v, N));
  sar(c, a, N);
  printf("sar: %u\n", hash_i(c, N));
  printf("dot: %d xor %d or %d and %d mul %d\n", dot(a, b, N), red_xor(a, N), red_or(a, N), red_and(b, N),
         red_mul(b, N));
  for (int i = 0; i < N; i++)
    fy[i] = (float)(i % 5);
  saxpy(fy, fx, 0.5f, N);
  printf("saxpy: %u\n", hash_f(fy, N));
  fdiv(fy, fx, N);
  printf("fdiv: %u\n", hash_f(fy, N));
  ftoi(c, fx, N);
  printf("ftoi: %u\n", hash_i(c, N));
  for (int n = 0; n <= 5; n++)
  {
    for (int i = 0; i < N; i++)
      dy[i] = 0;
    dscale(dy, dx, 3.0, n);
    printf("dscale %d: %u\n", n, hash_d(dy, N));
  }
  dscale(dy, dx, -0.25, N);
  printf("dscale: %u\n", hash_d(dy, N));
  for (int i = 0; i < N; i++)
    c[i] = i;
  scale_by_first(c + 1, c + 1, c + 3, 20);
  printf("first: %u\n", hash_i(c, N));
  scale_by_first(c, c, c + 8, 20);
  printf("first2: %u\n", hash_i(c, N));
  for (int i = 0; i < N; i++)
    c[i] = i;
  shift_down(c, N);
  printf("down: %u\n", hash_i(c, N));
  shift_up(c, N);
  printf("up: %u\n", hash_i(c, N));
  inplace(c, N);
  printf("inplace: %u\n", hash_i(c, N));
  for (int i = 0; i < N; i++)
    c[i] = 0;
  range(c, 3, 30);
  printf("range: %u\n", hash_i(c, N));
  range(c, 30, 3);
  printf("range2: %u\n", hash_i(c, N));
  /* overlapping add3: d one past x */
  for (int i = 0; i < N; i++)
    c[i] = i;
  add3(c + 1, c, b, 30);
  printf("overlap: %u\n", hash_i(c, N));
  add3(c, c + 1, b, 30);
  printf("overlap2: %u\n", hash_i(c, N));
  printf("local: %d %d %d\n", local_sum(0), local_sum(5), local_sum(64));
  return 0;
}
