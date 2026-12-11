/* ssa:vrp symbolic bounds a <= b + c: a binary search over n keeps hi <= n - 1
 * by induction (entry n - 1, back edge mid - 1 with mid <= hi), so mid < n and
 * hi < n are decided; relations chain (i < j, j < n => i < n); a select of
 * two values below n stays below n; i + 1 <= n inside `i < n`.  Every trap()
 * is dead; results must match the plain arithmetic. */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))

int traps;

NOINLINE void trap(int code)
{
  traps++;
  printf("TRAP %d\n", code);
}

NOINLINE int bsearch_n(const int *a, int n, int key)
{
  int lo = 0, hi = n - 1;
  while (lo <= hi)
  {
    int mid = (lo + hi) / 2;
    if (mid >= n || hi >= n)
      trap(1);
    if (a[mid] < key)
      lo = mid + 1;
    else if (a[mid] > key)
      hi = mid - 1;
    else
      return mid;
  }
  return -1 - lo;
}

NOINLINE int bsearch_span(const int *a, int n, int key)
{
  int lo = 0, hi = n;
  while (lo < hi)
  {
    int mid = lo + (hi - lo) / 2;
    if (mid >= n)
      trap(2);
    if (a[mid] < key)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo;
}

NOINLINE int chain(int i, int j, int n)
{
  if (i < j && j < n)
  {
    if (i >= n)
      trap(3);
    return n - i;
  }
  return 0;
}

NOINLINE int below_next(const int *a, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
  {
    if (i + 1 > n)
      trap(4);
    s += a[i] * (i + 1);
  }
  return s;
}

NOINLINE int select_below(int a, int b, int n)
{
  if (a < n && b < n)
  {
    int m = a > b ? a : b;
    if (m >= n)
      trap(5);
    return m;
  }
  return -1;
}

NOINLINE int triangle(const int *a, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    for (int j = i; j < n; j++)
    {
      if (j >= n || i > j)
        trap(6);
      s += a[j] - a[i];
    }
  return s;
}

int main(void)
{
  int a[40];
  for (int i = 0; i < 40; i++)
    a[i] = i * 3 + 1;
  for (int k = -2; k < 125; k += 11)
    printf("k %d: %d %d %d %d\n", k, bsearch_n(a, 40, k), bsearch_n(a, 7, k), bsearch_span(a, 40, k), bsearch_span(a, 0, k));
  printf("bsearch_n0 %d\n", bsearch_n(a, 0, 5));
  printf("chain %d %d %d %d\n", chain(1, 2, 3), chain(-5, 7, 8), chain(3, 2, 9), chain(0, 9, 9));
  printf("below_next %d %d %d\n", below_next(a, 0), below_next(a, 1), below_next(a, 40));
  printf("select_below %d %d %d %d\n", select_below(1, 2, 3), select_below(-7, -9, -6), select_below(5, 1, 5),
         select_below(2147483646, 0, 2147483647));
  printf("triangle %d %d\n", triangle(a, 1), triangle(a, 40));
  printf("traps %d\n", traps);
  return 0;
}
