/* GNU `a ?: b` whose condition is a compare or a `||` / `&&` chain: the
 * condition's 0/1 value is the result when it is true.  The chain was
 * duplicated before being materialized, so the copy named no symbol
 * (gcc torture pr68249: `m = b || c < 0 || c > 1 ? : c`). */
#include <stdio.h>

int b, c, m;

__attribute__((noinline)) static int f1(void) { return b || c < 0 || c > 1 ?: c; }
__attribute__((noinline)) static int f2(void) { return b && c > 3 ?: c + 10; }
__attribute__((noinline)) static int f3(void) { return c == 5 ?: -1; }
__attribute__((noinline)) static int f4(int x) { return (x > 2 || x < -2) ?: x * 7; }
__attribute__((noinline)) static long long f5(long long x) { return (x != 0 && x > 9) ?: x - 1; }

int main(void)
{
  int bs[] = {0, 1}, cs[] = {-3, 0, 1, 2, 4, 5};
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 6; j++)
    {
      b = bs[i], c = cs[j];
      m = b || c < 0 || c > 1 ?: c;
      printf("%d %d %d %d %d|", m, f1(), f2(), f3(), f4(cs[j]));
    }
  printf("\n%lld %lld %lld\n", f5(0), f5(4), f5(12));
  return 0;
}
