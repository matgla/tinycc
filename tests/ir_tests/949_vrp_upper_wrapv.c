/* ssa:vrp upper bounds under -fwrapv (test_qemu.py compiles this file with it):
 * signed arithmetic wraps, so a midpoint's sum or span, n - 1 as an upper
 * bound and an induction step may all wrap and none of their facts hold.
 * Results must match gcc -fwrapv. */
#include <stdio.h>
#include <limits.h>

#define NOINLINE __attribute__((noinline))

NOINLINE int sum_mid(int l, int r)
{
  if (l > r)
    return 0;
  int mid = (l + r) / 2;   /* wraps for two large values */
  return (mid < l ? 1 : 0) + (mid > r ? 2 : 0);
}

NOINLINE int span_mid(int l, int r)
{
  if (l > r)
    return 0;
  int mid = l + (r - l) / 2;   /* r - l wraps */
  return (mid < l ? 1 : 0) + (mid > r ? 2 : 0) + (mid < 0 ? 4 : 0);
}

NOINLINE int below_n(int n)
{
  int hi = n - 1;   /* n == INT_MIN: hi == INT_MAX */
  return hi >= n ? 1 : 0;
}

NOINLINE int step_wraps(int start)
{
  int count = 0;
  for (int i = start; i > 0; i += 0x40000000)   /* wraps to negative */
    if (++count > 10)
      break;
  return count;
}

NOINLINE int next_above(int i, int n)
{
  if (i < n)
    return i + 1 > n ? 1 : 0;
  return 2;
}

int main(void)
{
  printf("sum_mid %d %d\n", sum_mid(INT_MAX - 2, INT_MAX), sum_mid(1, 5));
  printf("span_mid %d %d\n", span_mid(INT_MIN, INT_MAX), span_mid(-3, 9));
  printf("below_n %d %d\n", below_n(INT_MIN), below_n(7));
  printf("step_wraps %d %d\n", step_wraps(1), step_wraps(0x7FFFFFF0));
  printf("next_above %d %d\n", next_above(INT_MAX - 1, INT_MAX), next_above(3, 4));
  return 0;
}
