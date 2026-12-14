/* Pointer-walking and count-down loops the x86_64 vectorizer takes: every
 * pointer stepped by its element size, the trip from `n--`, `for (; n; n--)`,
 * `p < end` or `p != end`, and afterwards each pointer advanced and the
 * counter lowered by the elements done (the scalar loop finishes). */
#include <stdio.h>
#include <stddef.h>

#define N 45

__attribute__((noinline)) void padd(int *d, const int *s, int k, int n)
{
  while (n--)
    *d++ = *s++ + k;
}

__attribute__((noinline)) void pscale(float *p, float *end, float f)
{
  for (; p < end; p++)
    *p *= f;
}

__attribute__((noinline)) int psum(const int *p, const int *end)
{
  int s = 0;
  while (p != end)
    s += *p++;
  return s;
}

__attribute__((noinline)) void cnt(int *d, const int *s, unsigned n)
{
  for (; n; n--)
  {
    *d = *s * 2 - 1;
    d++;
    s++;
  }
}

__attribute__((noinline)) void cnt64(double *d, const double *s, size_t n)
{
  while (n--)
    *d++ = *s++ * 0.5 + 1.0;
}

/* chars through pointers, widened into ints */
__attribute__((noinline)) void widen(int *d, const unsigned char *s, int n)
{
  while (n-- > 0)
    *d++ = *s++ * 3;
}

/* the pointers state after the loop: returned through the counter */
__attribute__((noinline)) const int *after(const int *p, int n, int *out)
{
  while (n--)
    *out++ = *p++ ^ 0x55;
  return p;
}

/* these stay scalar: a stride of two elements, a pointer walking down */
__attribute__((noinline)) void stride2(int *d, const int *s, int n)
{
  while (n--)
  {
    *d++ = *s;
    s += 2;
  }
}

__attribute__((noinline)) void down(int *d, const int *s, int n)
{
  const int *p = s + n;
  while (n--)
    *d++ = *--p;
}

static unsigned hash(const void *v, int n)
{
  const unsigned char *b = v;
  unsigned h = 2166136261u;
  for (int i = 0; i < n; i++)
    h = (h ^ b[i]) * 16777619u;
  return h;
}

int main(void)
{
  int a[2 * N], d[2 * N];
  float f[N];
  double x[N], y[N];
  unsigned char c[N];
  for (int i = 0; i < 2 * N; i++)
    a[i] = i * 13 - 200;
  for (int i = 0; i < N; i++)
  {
    f[i] = i * 0.5f - 3.0f;
    x[i] = i * 0.25 - 2.0;
    c[i] = (unsigned char)(i * 37 + 9);
  }
  for (int n = 0; n <= 9; n++)
  {
    for (int i = 0; i < 2 * N; i++)
      d[i] = -1;
    padd(d, a, 7, n);
    printf("%d: %u", n, hash(d, sizeof d));
    for (int i = 0; i < 2 * N; i++)
      d[i] = -1;
    cnt(d, a, (unsigned)n);
    printf(" %u %d\n", hash(d, sizeof d), psum(a, a + n));
  }
  padd(d, a, -3, N);
  printf("padd: %u\n", hash(d, sizeof d));
  pscale(f, f + N, 1.5f);
  printf("pscale: %u\n", hash(f, sizeof f));
  pscale(f + 3, f + 3, 2.0f);
  pscale(f + 5, f + 2, 2.0f); /* end before p: nothing */
  printf("pscale2: %u\n", hash(f, sizeof f));
  printf("psum: %d %d\n", psum(a, a + N), psum(a + 1, a + 2 * N - 3));
  cnt(d, a, N);
  printf("cnt: %u\n", hash(d, sizeof d));
  cnt64(y, x, N);
  printf("cnt64: %u\n", hash(y, sizeof y));
  widen(d, c, N);
  printf("widen: %u\n", hash(d, sizeof d));
  widen(d, c, -5); /* n negative: nothing */
  printf("widen2: %u\n", hash(d, sizeof d));
  const int *p = after(a + 2, 23, d);
  printf("after: %d %u\n", (int)(p - a), hash(d, sizeof d));
  stride2(d, a, N);
  printf("stride2: %u\n", hash(d, sizeof d));
  down(d, a, N);
  printf("down: %u\n", hash(d, sizeof d));
  /* overlapping: d one past s */
  for (int i = 0; i < 2 * N; i++)
    d[i] = i;
  padd(d + 1, d, 1, 40);
  printf("overlap: %u\n", hash(d, sizeof d));
  padd(d, d + 1, 1, 40);
  printf("overlap2: %u\n", hash(d, sizeof d));
  return 0;
}
