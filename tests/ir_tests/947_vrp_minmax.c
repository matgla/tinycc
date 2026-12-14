/* ssa:vrp min/max: a select whose arms are its compared values folds to one
 * arm under a non-strict a <= b (on a == b both arms are equal), from a
 * relation, from ranges, or from a symbolic bound.  Results must match the
 * plain arithmetic. */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))

NOINLINE int rel_minmax(int a, int b)
{
  if (a <= b)
  {
    int mn = a < b ? a : b;
    int mx = a > b ? a : b;
    int mn2 = b >= a ? a : b;
    int mx2 = a <= b ? b : a;
    return mn * 1000 + mx * 100 + mn2 * 10 + mx2;
  }
  return -1;
}

NOINLINE int range_minmax(int a, int b)
{
  if (a < 0 || a > 10 || b < 10 || b > 20)
    return -1;
  int mn = a < b ? a : b;
  int mx = a > b ? a : b;
  return mn * 100 + mx;
}

NOINLINE unsigned uns_minmax(int a, int b)
{
  if (a < 0 || b < a)
    return 0;
  unsigned mn = (unsigned)a < (unsigned)b ? (unsigned)a : (unsigned)b;
  unsigned mx = (unsigned)a >= (unsigned)b ? (unsigned)a : (unsigned)b;
  return mn * 1000u + mx;
}

NOINLINE int clamp_sum(const int *p, int n, int lim)
{
  int s = 0;
  for (int i = 0; i < n; i++)
  {
    int k = i < lim ? i : lim;
    s += p[k & 15] + k;
  }
  return s;
}

NOINLINE int sym_minmax(int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
  {
    int j = i + 1;
    int m = j < n ? j : n;   /* j <= n: m is j */
    s += m;
  }
  return s;
}

int main(void)
{
  int p[16];
  for (int i = 0; i < 16; i++)
    p[i] = 3 * i - 11;
  printf("rel %d %d %d %d\n", rel_minmax(1, 5), rel_minmax(4, 4), rel_minmax(-8, -2), rel_minmax(6, 3));
  printf("range %d %d %d %d\n", range_minmax(0, 20), range_minmax(10, 10), range_minmax(7, 13), range_minmax(11, 15));
  printf("uns %u %u %u\n", uns_minmax(3, 9), uns_minmax(5, 5), uns_minmax(-1, 2));
  printf("clamp %d %d %d\n", clamp_sum(p, 10, 4), clamp_sum(p, 3, 10), clamp_sum(p, 0, 1));
  printf("sym %d %d %d\n", sym_minmax(0), sym_minmax(1), sym_minmax(50));
  return 0;
}
