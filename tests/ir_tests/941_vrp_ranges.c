/* ssa:vrp range facts that must be USED: a dominating `left <= right` makes
 * right - left non-negative, so the signed /2 of the binary search is a plain
 * shift; induction-variable lower bounds turn i / 4 and i % 8 into a shift
 * and a mask and drop the LP64 sign extension of a[i]; compares the ranges
 * and relations decide fold.  Results must match the plain arithmetic. */
#include <stdio.h>

int data[128];

__attribute__((noinline)) int bsearch_mid(int target)
{
  int left = 0, right = 127, steps = 0;
  while (left <= right)
  {
    int mid = left + ((right - left) / 2);
    steps++;
    if (data[mid] == target)
      return mid * 100 + steps;
    if (data[mid] < target)
      left = mid + 1;
    else
      right = mid - 1;
  }
  return -steps;
}

__attribute__((noinline)) int bsearch_div4(int lo, int hi, int target)
{
  while (lo < hi)
  {
    int mid = lo + (hi - lo) / 4;
    if (data[mid] < target)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo;
}

__attribute__((noinline)) int iv_divmod(int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += data[i / 4] + i % 8 + (i >> 1) % 3;
  return s;
}

__attribute__((noinline)) int iv_step(int n)
{
  int s = 0;
  for (int i = 3; i < n; i += 5)
    s += data[i] / 2 + data[i - 3] % 4;
  return s;
}

__attribute__((noinline)) int masked_index(const unsigned char *p, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += data[p[i] & 63] + data[(p[i] >> 2) % 32];
  return s;
}

__attribute__((noinline)) int relation_folds(int a, int b)
{
  int r = 0;
  if (a < b)
  {
    if (b > a) r += 1;          /* always */
    if (a >= b) r += 1000;      /* never */
    r += (b - a) / 2;           /* b - a >= 1 */
  }
  if (a <= b && a >= 0)
  {
    if ((unsigned)a <= (unsigned)b) r += 10;   /* both non-negative */
    r += (b - a) % 4;
  }
  return r;
}

__attribute__((noinline)) long long widen(int n)
{
  long long s = 0;
  for (int i = 0; i < n; i++)
    s += (long long)i * 1000003 + (long long)(i / 2);
  return s;
}

__attribute__((noinline)) int bounds_checked(int n)
{
  int s = 0;
  for (int i = 0; i < n && i < 128; i++)
  {
    if (i >= 128)
      return -1;
    s += data[i];
  }
  return s;
}

int main(void)
{
  unsigned char bytes[64];
  for (int i = 0; i < 128; i++)
    data[i] = i * 5 + 11;
  for (int i = 0; i < 64; i++)
    bytes[i] = (unsigned char)(i * 37 + 3);
  for (int t = 0; t < 700; t += 53)
    printf("bs %d: %d %d\n", t, bsearch_mid(t), bsearch_div4(0, 127, t));
  printf("iv %d %d %d %d\n", iv_divmod(0), iv_divmod(1), iv_divmod(77), iv_divmod(128));
  printf("step %d %d %d\n", iv_step(3), iv_step(4), iv_step(128));
  printf("mask %d %d\n", masked_index(bytes, 64), masked_index(bytes, 0));
  printf("rel %d %d %d %d %d\n", relation_folds(1, 9), relation_folds(9, 1), relation_folds(4, 4),
         relation_folds(-7, 6), relation_folds(0, 2147483647));
  printf("widen %lld %lld\n", widen(5), widen(1000));
  printf("bounds %d %d %d\n", bounds_checked(0), bounds_checked(100), bounds_checked(1000));
  return 0;
}
