/* Loops the x86_64 vectorizer runs in int lanes over char/short memory:
 * narrow loads extended (by their signedness), narrow stores truncated,
 * every char/short-typed value re-extended as the program reads it (a cast
 * to unsigned char in the middle of int arithmetic wraps), and char loops
 * their own lanes cannot take (>>, compares, reductions) in int lanes. */
#include <stdio.h>

#define N 61

__attribute__((noinline)) void u8_to_int(int *d, const unsigned char *s, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] * 3 - 100;
}

__attribute__((noinline)) void s8_to_int(int *d, const signed char *s, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = (s[i] >> 1) + s[i] * s[i];
}

__attribute__((noinline)) void s16_to_int(int *d, const short *s, const unsigned short *u, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] - u[i] + (u[i] >> 3);
}

__attribute__((noinline)) void int_to_u8(unsigned char *d, const int *s, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] * 7 + 3;
}

__attribute__((noinline)) void int_to_s16(short *d, const int *s, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] - 40000;
}

/* a cast in the middle: (unsigned char)(x + 200) wraps before the * 2 */
__attribute__((noinline)) void wrap_mid(int *d, const int *s, int n)
{
  for (int i = 0; i < n; i++)
  {
    unsigned char t = s[i] + 200;
    signed char u = s[i] * 3;
    d[i] = t * 2 + u;
  }
}

/* chars and shorts in one loop */
__attribute__((noinline)) void mixed(short *d, const unsigned char *a, const signed char *b, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = a[i] * b[i] - (short)i * 3;
}

/* char loops that need int values: >>, a compare, a reduction */
__attribute__((noinline)) void avg(unsigned char *d, const unsigned char *a, const unsigned char *b, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = (a[i] + b[i] + 1) >> 1;
}

__attribute__((noinline)) void clip(unsigned char *d, const unsigned char *a, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = a[i] > 100 ? 100 : a[i];
}

__attribute__((noinline)) int sum_sq(const signed char *a, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += a[i] * a[i] - a[i];
  return s;
}

/* in place, a char array widened and written back */
__attribute__((noinline)) void inplace(unsigned char *d, int k, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = d[i] * k >> 2;
}

static unsigned hash(const void *v, int n)
{
  const unsigned char *p = v;
  unsigned h = 2166136261u;
  for (int i = 0; i < n; i++)
    h = (h ^ p[i]) * 16777619u;
  return h;
}

int main(void)
{
  unsigned char u8[N], o8[N];
  signed char s8[N];
  short s16[N], o16[N];
  unsigned short u16[N];
  int i32[N], d[N];
  for (int i = 0; i < N; i++)
  {
    u8[i] = (unsigned char)(i * 37 + 200);
    s8[i] = (signed char)(i * 53 - 90);
    s16[i] = (short)(i * 1777 - 30000);
    u16[i] = (unsigned short)(i * 2311 + 40000);
    i32[i] = i * 977 - 25000;
  }
  for (int n = 0; n <= 9; n++)
  {
    for (int i = 0; i < N; i++)
      d[i] = 0;
    u8_to_int(d, u8, n);
    printf("%d: %u", n, hash(d, sizeof d));
    for (int i = 0; i < N; i++)
      o8[i] = 0;
    int_to_u8(o8, i32, n);
    printf(" %u %d\n", hash(o8, N), sum_sq(s8, n));
  }
  u8_to_int(d, u8, N);
  printf("u8: %u\n", hash(d, sizeof d));
  s8_to_int(d, s8, N);
  printf("s8: %u\n", hash(d, sizeof d));
  s16_to_int(d, s16, u16, N);
  printf("s16: %u\n", hash(d, sizeof d));
  int_to_u8(o8, i32, N);
  printf("to_u8: %u\n", hash(o8, N));
  int_to_s16(o16, i32, N);
  printf("to_s16: %u\n", hash(o16, sizeof o16));
  wrap_mid(d, i32, N);
  printf("wrap: %u\n", hash(d, sizeof d));
  mixed(o16, u8, s8, N);
  printf("mixed: %u\n", hash(o16, sizeof o16));
  avg(o8, u8, (unsigned char *)s8, N);
  printf("avg: %u\n", hash(o8, N));
  clip(o8, u8, N);
  printf("clip: %u\n", hash(o8, N));
  printf("sum_sq: %d\n", sum_sq(s8, N));
  for (int i = 0; i < N; i++)
    o8[i] = u8[i];
  inplace(o8, 5, N);
  printf("inplace: %u\n", hash(o8, N));
  /* overlapping: widen into an int array aliasing the chars */
  for (int i = 0; i < N; i++)
    o8[i] = u8[i];
  avg(o8 + 1, o8, o8, 40);
  printf("overlap: %u\n", hash(o8, N));
  return 0;
}
