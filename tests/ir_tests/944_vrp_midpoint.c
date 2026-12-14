/* ssa:vrp midpoints: x + (y - x) / 2^k, (x + y) / 2 and (x + y) >> 1 of x <= y
 * lie in [x, y], so every binary search below keeps mid inside the table and
 * its bounds checks fold; mid >= 0 also makes mid / 2 and mid % 4 a shift and
 * a mask.  Results must match the plain arithmetic. */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))

int data[128];
int traps;

NOINLINE void trap(int code)
{
  traps++;
  printf("TRAP %d\n", code);
}

#define CHECK(m, code) \
  do \
  { \
    if ((unsigned)(m) >= 128u) \
      trap(code); \
  } while (0)

NOINLINE int bs_span_div(int target)
{
  int l = 0, r = 127, steps = 0;
  while (l <= r)
  {
    int mid = l + (r - l) / 2;
    CHECK(mid, 1);
    steps++;
    if (data[mid] == target)
      return mid * 100 + steps + mid / 2 + mid % 4;
    if (data[mid] < target)
      l = mid + 1;
    else
      r = mid - 1;
  }
  return -steps;
}

NOINLINE int bs_sum_div(int target)
{
  int l = 0, r = 127, steps = 0;
  while (l <= r)
  {
    int mid = (l + r) / 2;
    CHECK(mid, 2);
    steps++;
    if (data[mid] == target)
      return mid * 100 + steps;
    if (data[mid] < target)
      l = mid + 1;
    else
      r = mid - 1;
  }
  return -steps;
}

NOINLINE int bs_sum_shift(int target)
{
  int l = 0, r = 127, steps = 0;
  while (l <= r)
  {
    int mid = (l + r) >> 1;
    CHECK(mid, 3);
    steps++;
    if (data[mid] == target)
      return mid * 100 + steps;
    if (data[mid] < target)
      l = mid + 1;
    else
      r = mid - 1;
  }
  return -steps;
}

NOINLINE int bs_span_shift_swapped(int target)
{
  int l = 0, r = 127, steps = 0;
  while (l <= r)
  {
    int mid = ((r - l) >> 1) + l;
    CHECK(mid, 4);
    steps++;
    if (data[mid] == target)
      return mid * 100 + steps;
    if (data[mid] < target)
      l = mid + 1;
    else
      r = mid - 1;
  }
  return -steps;
}

NOINLINE int lower_bound4(int target)
{
  int lo = 0, hi = 127;
  while (lo < hi)
  {
    int mid = lo + (hi - lo) / 4;
    CHECK(mid, 5);
    if (data[mid] < target)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo;
}

NOINLINE int mid_of(int a, int b)
{
  if (a < 0 || a > b || b > 1000)
    return -1;
  int m = a + (b - a) / 2;
  if (m < a || m > b || m > 1000)
    trap(6);
  return m / 2 + m % 4;
}

int main(void)
{
  for (int i = 0; i < 128; i++)
    data[i] = i * 5 + 11;
  for (int t = 0; t < 700; t += 37)
    printf("t %d: %d %d %d %d %d\n", t, bs_span_div(t), bs_sum_div(t), bs_sum_shift(t), bs_span_shift_swapped(t),
           lower_bound4(t));
  printf("mid_of %d %d %d %d %d\n", mid_of(0, 0), mid_of(3, 10), mid_of(999, 1000), mid_of(5, 4), mid_of(-1, 3));
  printf("traps %d\n", traps);
  return 0;
}
