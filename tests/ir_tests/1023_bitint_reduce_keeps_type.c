#include <stdio.h>

static volatile unsigned _BitInt(33) a = 0x1ffffffffuwb;
static volatile _BitInt(40) s = 0x7fffffffffwb;
static volatile unsigned _BitInt(48) u48 = 0xffffffffffffuwb;
static volatile _BitInt(63) s63 = 0x3fffffffffffffffwb;
static volatile long long ll = 0x123456789abcLL;

int main(void)
{
  unsigned long long r1 = (a + a) << 1;
  long long r2 = (s + 1) * 2;
  unsigned long long r3 = ((unsigned _BitInt(33))ll) << 3;
  unsigned long long r4 = (u48 + 1) * 3;
  long long r5 = (s63 - 1) + 2;
  printf("%llx %llx %llx %llx %llx\n",
         r1, (unsigned long long)r2, r3, r4, (unsigned long long)r5);
  printf("%d %d %d %d\n",
         (int)_Generic(a + a, unsigned _BitInt(33): 1, default: 0),
         (int)_Generic(s + 1wb, _BitInt(40): 1, default: 0),
         (int)_Generic(u48 * 3wb, unsigned _BitInt(48): 1, default: 0),
         (int)_Generic(s63 << 1, _BitInt(63): 1, default: 0));
  return 0;
}
