/* ssa:vrp upper-bound negatives: one case per rule where the fact does NOT
 * hold and nothing may fold.  An unsigned compare against a value that may be
 * negative, a non-strict compare reaching its bound, a merge with one edge that
 * does not establish the relation, a span without x <= y, (x + y) / 4, an
 * unsigned (wrapping) midpoint, a bound that changes inside the loop, a
 * remainder whose dividend reaches the divisor or is negative, a select whose
 * arm is not a compared value, an unsigned min over a negative value.
 * Results must match the plain arithmetic. */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))

NOINLINE int uns_vs_negative(int i, int n)
{
  if (n < -5 || n > 5 || i < 0)
    return -1;
  if ((unsigned)i < (unsigned)n)
    return i > 5 ? 100 + i : i;   /* n == -1: i may be anything non-negative */
  return -2;
}

NOINLINE int le_reaches(int i, int n)
{
  if (n > 10)
    return -1;
  if (i <= n)
    return i == 10 ? 1000 : i >= 10 ? 2000 : i;
  return -2;
}

NOINLINE int merge_one_edge(int a, int n)
{
  int x;
  if (a < n)
    x = a;
  else
    x = n + 5;
  return x >= n ? 1 : 0;
}

NOINLINE int rotated_one_edge(int n, int step)
{
  int s = 0, i = 0;
  if (i < n)
    do
    {
      s += i;
      i += step;
    } while (i < n && s < 1000);   /* the exit tests s too: i may pass n */
  return i > n ? 10000 + s : s;
}

NOINLINE int span_no_relation(int l, int r)
{
  int mid = l + (r - l) / 2;
  return (mid < l ? 100 : 0) + (mid > r ? 10 : 0) + mid;
}

NOINLINE int quarter_sum(int x, int y)
{
  if (x > y)
    return -1;
  int m = (x + y) / 4;
  return m < x ? 1000 + m : m;
}

NOINLINE unsigned uns_mid(unsigned l, unsigned r)
{
  unsigned mid = l + (r - l) / 2;
  return mid > r ? 100000u + mid % 1000u : mid;
}

NOINLINE int moving_bound(int n)
{
  int lim = n, over = 0;
  for (int i = 0; i < lim; i++)
  {
    if (i >= n)
      over++;
    lim += i & 1;
    if (lim > 100)
      break;
  }
  return over;
}

NOINLINE int mod_reaches(int n)
{
  int s = 0;
  for (int i = -5; i <= n; i++)
    s += i % 10 * 7 + i / 10;
  return s;
}

NOINLINE int arm_not_compared(int a, int b, int c)
{
  if (a <= b)
    return a < b ? a : c;   /* a == b picks c */
  return -1;
}

NOINLINE unsigned uns_min_negative(int a, int b)
{
  if (a <= b)
    return (unsigned)a < (unsigned)b ? (unsigned)a : (unsigned)b;   /* a = -1: b is the unsigned min */
  return 0;
}

NOINLINE int reg_mod_equal(int i, int k)
{
  if (i >= 0 && i <= k && k > 0)
    return i % k + 10 * (i / k);   /* i == k: 0 and 1 */
  return -1;
}

int main(void)
{
  printf("uns_vs_negative %d %d %d\n", uns_vs_negative(1000, -1), uns_vs_negative(3, 5), uns_vs_negative(6, 2));
  printf("le_reaches %d %d %d\n", le_reaches(10, 10), le_reaches(4, 10), le_reaches(11, 10));
  printf("merge_one_edge %d %d\n", merge_one_edge(1, 5), merge_one_edge(9, 5));
  printf("rotated_one_edge %d %d %d\n", rotated_one_edge(10, 3), rotated_one_edge(10, 2), rotated_one_edge(0, 1));
  printf("span_no_relation %d %d %d\n", span_no_relation(10, 0), span_no_relation(0, 10), span_no_relation(-9, -20));
  printf("quarter_sum %d %d %d\n", quarter_sum(10, 10), quarter_sum(-8, 0), quarter_sum(5, 4));
  printf("uns_mid %u %u\n", uns_mid(10u, 4u), uns_mid(4u, 10u));
  printf("moving_bound %d %d\n", moving_bound(5), moving_bound(0));
  printf("mod_reaches %d %d\n", mod_reaches(10), mod_reaches(-3));
  printf("arm_not_compared %d %d %d\n", arm_not_compared(3, 3, 77), arm_not_compared(2, 3, 77), arm_not_compared(4, 3, 77));
  printf("uns_min_negative %u %u\n", uns_min_negative(-1, 5), uns_min_negative(2, 5));
  printf("reg_mod_equal %d %d %d\n", reg_mod_equal(7, 7), reg_mod_equal(3, 7), reg_mod_equal(0, 1));
  return 0;
}
