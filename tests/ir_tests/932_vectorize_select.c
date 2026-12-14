/* Conditionals in loops the x86_64 vectorizer if-converts: both arms run in
 * every lane and a compare mask picks each lane's value.  Stores, the
 * increment and reductions are never conditional, and a load in an arm is
 * taken only when every iteration reads that element anyway (it may not be
 * there otherwise: see guarded()). */
#include <stdio.h>
#include <stddef.h>

#define N 53

__attribute__((noinline)) void vmax(int *d, const int *a, const int *b, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = a[i] > b[i] ? a[i] : b[i];
}

__attribute__((noinline)) void vminu(unsigned *d, const unsigned *a, const unsigned *b, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = a[i] < b[i] ? a[i] : b[i];
}

__attribute__((noinline)) void vabs(int *d, const int *a, int n)
{
  for (int i = 0; i < n; i++)
  {
    int t = a[i];
    if (t < 0)
      t = -t;
    d[i] = t;
  }
}

__attribute__((noinline)) void clamp(int *d, const int *a, int lo, int hi, int n)
{
  for (int i = 0; i < n; i++)
  {
    int t = a[i];
    if (t < lo)
      t = lo;
    else if (t > hi)
      t = hi;
    d[i] = t * 2 + 1;
  }
}

__attribute__((noinline)) void parity(int *d, const int *a, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = (i & 1) ? a[i] - i : a[i] + 100;
}

__attribute__((noinline)) int count_eq(const int *a, const int *b, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
  {
    int t = 0;
    if (a[i] == b[i])
      t = 1;
    else if (a[i] != 3)
      t = 2;
    s += t;
  }
  return s;
}

__attribute__((noinline)) void ucmp(unsigned *d, const unsigned *a, unsigned k, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = a[i] >= k ? a[i] - k : a[i] + k * 2;
}

/* a load only in an arm, of an element no iteration reads otherwise: the
 * pointer may be null where the condition is false -- scalar */
__attribute__((noinline)) void guarded(int *d, const int *c, const int *a, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = c[i] ? a[i] : -1;
}

/* a conditional store: scalar (no store may be invented) */
__attribute__((noinline)) void clampz(int *d, int n)
{
  for (int i = 0; i < n; i++)
    if (d[i] < 0)
      d[i] = 0;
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
  int a[N], b[N], d[N], c[N];
  unsigned ua[N], ub[N], ud[N];
  for (int i = 0; i < N; i++)
  {
    a[i] = (i * 37) % 29 - 14;
    b[i] = (i * 11) % 23 - 11;
    c[i] = i % 3 == 0;
    ua[i] = (unsigned)(i * 0x9e3779b9u);
    ub[i] = (unsigned)(i * 0x7f4a7c15u + 3);
  }
  for (int n = 0; n <= 12; n++)
  {
    vmax(d, a, b, n);
    unsigned h = hash(d, 4 * n);
    vminu(ud, ua, ub, n);
    printf("%d: %u %u %d\n", n, h, hash(ud, 4 * n), count_eq(a, b, n));
  }
  vmax(d, a, b, N);
  printf("max: %u\n", hash(d, sizeof d));
  vminu(ud, ua, ub, N);
  printf("minu: %u\n", hash(ud, sizeof ud));
  vabs(d, a, N);
  printf("abs: %u\n", hash(d, sizeof d));
  clamp(d, a, -5, 7, N);
  printf("clamp: %u\n", hash(d, sizeof d));
  parity(d, a, N);
  printf("parity: %u\n", hash(d, sizeof d));
  for (int i = 0; i < N; i++)
    b[i] = i % 4 == 0 ? a[i] : 3;
  printf("count: %d\n", count_eq(a, b, N));
  ucmp(ud, ua, 0x80000000u, N);
  printf("ucmp: %u\n", hash(ud, sizeof ud));
  for (int i = 0; i < N; i++)
    c[i] = 0;
  guarded(d, c, NULL, N);
  printf("guarded: %u\n", hash(d, sizeof d));
  for (int i = 0; i < N; i++)
    d[i] = a[i];
  clampz(d, N);
  printf("clampz: %u\n", hash(d, sizeof d));
  /* overlapping: the max into its own input */
  vmax(a + 1, a, b, 40);
  printf("overlap: %u\n", hash(a, sizeof a));
  return 0;
}
