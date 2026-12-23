/* ssa:vrp took the second register of `a & b` for the constant 0 when it asked
 * what the 32-bit AND leaves in a 64-bit value, so `(u64)(a & b)` had the range
 * [0, 0]: compares folded, a masked index and the high word of a product became 0
 * (the Zig kernel wrote every hash map entry's metadata into slot 0). */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))
typedef unsigned long long u64;

NOINLINE int compare(unsigned a, unsigned b)
{
  u64 x = a & b;
  return x > 5;
}

NOINLINE unsigned masked_index(u64 h, unsigned a, unsigned b, unsigned base)
{
  return base + (unsigned)(h & (u64)(a & b));
}

/* the mask itself becomes a register only once the shift count folds */
static unsigned wrap(unsigned v, unsigned bits)
{
  return v & (~0u >> (unsigned char)(32 - bits));
}

NOINLINE unsigned slot(u64 h, unsigned cap, unsigned base)
{
  unsigned mask = wrap(cap - 1, 32);
  return base + (unsigned)(h & mask);
}

NOINLINE long long product(long long x, long long y)
{
  return ((x < 0) & (y != 0)) * (-__LONG_LONG_MAX__ - 1);
}

NOINLINE int lowest_bit_hash(unsigned x)
{
  return (int)(((x & -x) * 0x03f08c5392f756cdULL) >> 58);
}

NOINLINE int still_bounded(unsigned a)
{
  u64 x = a & 7u;
  return x > 7;
}

int main(void)
{
  printf("%d %d\n", compare(0xffu, 0x3cu), compare(0xf0u, 0x0fu));
  printf("%u\n", masked_index(0x123456789abcdef5ull, 0xffu, 0x1fu, 100));
  printf("%u\n", slot(0xfffffff700000005ull, 8, 100));
  printf("%llx %llx\n", product(-1, 1), product(1, 1));
  printf("%d %d\n", lowest_bit_hash(8), lowest_bit_hash(0x80000000u));
  printf("%d\n", still_bounded(~0u));
  return 0;
}
