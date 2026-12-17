#include <stdio.h>

static volatile _BitInt(9) v0 = -124wb;
static volatile unsigned _BitInt(31) v2 = 1657281963uwb;
static volatile unsigned _BitInt(1) u1 = 1uwb;
static volatile unsigned _BitInt(8) u8 = 200uwb;
static volatile unsigned _BitInt(16) u16 = 50000uwb;
static volatile unsigned _BitInt(32) u32 = 3000000000uwb;
static volatile unsigned _BitInt(33) u33 = 0x100000001uwb;
static volatile unsigned _BitInt(63) u63 = 0x7fffffffffffffffuwb;
static volatile unsigned _BitInt(64) u64 = 0xffffffffffffffffuwb;

int main(void)
{
  int r = v0 / (v2 | 1);
  printf("%d %d\n", r, (int)_Generic(v2 | 1, int: 1, unsigned: 2, default: 0));
  printf("%d %d %d %d\n",
         (int)_Generic(u1 + 1, int: 1, unsigned: 2, default: 0),
         (int)_Generic(u8 + 1, int: 1, unsigned: 2, default: 0),
         (int)_Generic(u16 + 1, int: 1, unsigned: 2, default: 0),
         (int)_Generic(u32 + 1, int: 1, unsigned: 2, default: 0));
  printf("%d %d %d %d\n",
         (int)_Generic(u32 + 1LL, long long: 1, unsigned long long: 2, default: 0),
         (int)_Generic(u33 + 1, unsigned _BitInt(33): 1, unsigned: 2, default: 0),
         (int)_Generic(u63 + 1LL, long long: 1, unsigned long long: 2, default: 0),
         (int)_Generic(u64 + 1LL, long long: 1, unsigned long long: 2, default: 0));
  return 0;
}
