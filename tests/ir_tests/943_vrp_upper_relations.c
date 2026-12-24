/* ssa:vrp upper bounds from relations: a register compare bounds each side by
 * the other's range (i < m with m <= 64 puts i under 63), a rotated loop's phi
 * keeps the relation its guard and back edge establish, a clamp's merge keeps
 * the bound of each incoming edge.  Every trap() below is dead and folds away;
 * the results must match the plain arithmetic. */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))

int g[128];
int traps;

NOINLINE void trap(int code)
{
  traps++;
  printf("TRAP %d\n", code);
}

NOINLINE int clamp_loop(int n)
{
  int s = 0;
  int m = n > 64 ? 64 : n;
  for (int i = 0; i < m; i++)
  {
    if (i >= 64)
      trap(1);
    s += g[i];
  }
  return s;
}

NOINLINE int unsigned_check(int n)
{
  if (n > 50 || n < 0)
    return -1;
  int s = 0, i = 0;
  while (i < n)
  {
    if ((unsigned)i >= 50u)
      trap(2);
    s += g[i] * i;
    i++;
  }
  return s;
}

NOINLINE int rotated(int k)
{
  int s = 0, n = k & 255;
  for (int i = 0; i < n; i++)
  {
    if (i > 254)
      trap(3);
    s += (i & 7) + g[i & 127];
  }
  return s;
}

NOINLINE int larger_side(int i, int n)
{
  if (i < 10)
    return 0;
  if (n > i)
  {
    if (n <= 10)
      trap(4);
    return n - i;
  }
  return 1;
}

NOINLINE int clamp_merge(int v)
{
  int x = v;
  if (x < 0)
    x = 0;
  if (x > 99)
    x = 99;
  if (x >= 100 || x < 0)
    trap(5);
  return g[x] + x;
}

NOINLINE int equal_side(int a, int b)
{
  if (b < 0 || b > 9)
    return -1;
  if (a == b)
  {
    if (a > 9)
      trap(6);
    return a * 3;
  }
  return 7;
}

NOINLINE int unsigned_below(unsigned i, int n)
{
  if (n < 1 || n > 1000)
    return -1;
  if (i < (unsigned)n)
  {
    if ((int)i < 0 || (int)i >= 1000)
      trap(7);
    return (int)i / 4 + (int)i % 8;
  }
  return -2;
}

NOINLINE int nested(int n, int k)
{
  int s = 0, m = k;
  if (m > 20)
    m = 20;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < m; j++)
    {
      if (j > 19)
        trap(8);
      s += g[j] - i;
    }
  return s;
}

int main(void)
{
  for (int i = 0; i < 128; i++)
    g[i] = i * 7 - 300;
  printf("clamp_loop %d %d %d %d\n", clamp_loop(0), clamp_loop(5), clamp_loop(64), clamp_loop(1000));
  printf("unsigned_check %d %d %d %d\n", unsigned_check(-3), unsigned_check(0), unsigned_check(17), unsigned_check(50));
  printf("rotated %d %d %d\n", rotated(0), rotated(9), rotated(511));
  printf("larger_side %d %d %d %d\n", larger_side(3, 50), larger_side(10, 11), larger_side(40, 39), larger_side(12, 2147483647));
  printf("clamp_merge %d %d %d %d\n", clamp_merge(-50), clamp_merge(0), clamp_merge(42), clamp_merge(5000));
  printf("equal_side %d %d %d %d\n", equal_side(4, 4), equal_side(9, 9), equal_side(3, 8), equal_side(5, 12));
  printf("unsigned_below %d %d %d %d\n", unsigned_below(0, 1), unsigned_below(999, 1000), unsigned_below(77, 50),
         unsigned_below(4294967295u, 10));
  printf("nested %d %d %d\n", nested(0, 5), nested(3, 7), nested(2, 99));
  printf("traps %d\n", traps);
  return 0;
}
