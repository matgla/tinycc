/* FP compares in loops the x86_64 vectorizer if-converts (cmpps/cmppd):
 * each condition keeps C's meaning for NaN -- < <= == false, != true. */
#include <stdio.h>
#include <math.h>

#define N 37

__attribute__((noinline)) void fabsv(float *d, const float *a, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = a[i] < 0.0f ? -a[i] : a[i];
}

__attribute__((noinline)) void fmaxv(float *d, const float *a, const float *b, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = a[i] > b[i] ? a[i] : b[i];
}

__attribute__((noinline)) void dsel(double *d, const double *a, const double *b, int n)
{
  for (int i = 0; i < n; i++)
  {
    double t = a[i] * 2.0;
    if (a[i] >= b[i])
      t = b[i] - 1.0;
    else if (a[i] != b[i] * 0.5)
      t = t + b[i];
    d[i] = t;
  }
}

__attribute__((noinline)) void fcases(float *d, const float *a, const float *b, int n)
{
  for (int i = 0; i < n; i++)
  {
    float t = 0.0f;
    if (a[i] <= b[i])
      t += 1.0f;
    if (a[i] == b[i])
      t += 10.0f;
    if (a[i] != b[i])
      t += 100.0f;
    if (!(a[i] < b[i]))
      t += 1000.0f;
    d[i] = t;
  }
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
  float a[N], b[N], d[N];
  double da[N], db[N], dd[N];
  volatile float zero = 0.0f;
  for (int i = 0; i < N; i++)
  {
    a[i] = (float)((i * 7) % 11) - 5.0f;
    b[i] = (float)((i * 5) % 9) - 4.0f;
    if (i % 7 == 3)
      a[i] = zero / zero; /* NaN */
    if (i % 9 == 4)
      b[i] = zero / zero;
    da[i] = a[i];
    db[i] = b[i];
  }
  for (int n = 0; n <= 9; n++)
  {
    for (int i = 0; i < N; i++)
      d[i] = 0;
    fcases(d, a, b, n);
    printf("%d: %u\n", n, hash(d, sizeof d));
  }
  fabsv(d, a, N);
  for (int i = 0; i < N; i++)
    if (isnan(d[i]))
      d[i] = 12345.0f; /* NaN's sign is the vector's business */
  printf("abs: %u\n", hash(d, sizeof d));
  fmaxv(d, a, b, N);
  for (int i = 0; i < N; i++)
    if (isnan(d[i]))
      d[i] = 12345.0f;
  printf("max: %u\n", hash(d, sizeof d));
  dsel(dd, da, db, N);
  for (int i = 0; i < N; i++)
    if (isnan(dd[i]))
      dd[i] = 12345.0;
  printf("dsel: %u\n", hash(dd, sizeof dd));
  fcases(d, a, b, N);
  printf("cases: %u\n", hash(d, sizeof d));
  return 0;
}
