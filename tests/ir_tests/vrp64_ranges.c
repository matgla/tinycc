/* ssa:vrp 64-bit ranges: the folds hold, and the shapes that only look
   foldable (wrapping adds, unguarded subtracts, signed compares of values
   with bit 63 set, shifts that leave the word) still take both arms. */
#include <stdio.h>
typedef unsigned long long u64;
typedef long long i64;

static volatile u64 v_big = 0xFFFFFFFFFFFFFFF0ull, v_one = 1, v_x = 0x123456789ABCDEFull;
static volatile int v_c = 9;

__attribute__((noinline)) u64 mask_shift(u64 x)
{
  u64 m = (x & 0xFFFFFull) << 3;
  if (m >= (1ull << 40))
    return 77;
  return m;
}
__attribute__((noinline)) u64 implicit_bit_sum(u64 x, u64 y)
{
  u64 a = x & ((1ull << 52) - 1), b = y & ((1ull << 52) - 1);
  a |= 1ull << 52;
  u64 s = (a << 3) + (b << 3);
  if (s == 0 || s >= (1ull << 57))
    return 77;
  return s;
}
__attribute__((noinline)) u64 guarded_sub(u64 x, u64 y)
{
  u64 a = x & 0xFFFF, b = y & 0xFFFF;
  if (a >= b)
  {
    u64 d = a - b;
    if (d > 0xFFFF)
      return 77;
    return d;
  }
  return 0;
}
__attribute__((noinline)) u64 variable_shift(u64 x, int c)
{
  u64 a = x & ((1ull << 56) - 1);
  if (c > 0 && c < 64)
  {
    u64 r = a >> c;
    if (r >= (1ull << 55))
      return 77;
    return r;
  }
  return 0;
}
/* reachable: the add wraps */
__attribute__((noinline)) int wrap_add(u64 x)
{
  u64 s = (x | 0xFFFFFFFF00000000ull) + 0x100000000ull;
  return s < 0x100000000ull;
}
/* reachable: no guard orders a and b */
__attribute__((noinline)) int unguarded_sub(u64 x, u64 y)
{
  u64 a = x & 0xFF, b = y & 0xFF;
  return (a - b) > 0xFF;
}
/* reachable: a signed compare of a value with bit 63 set */
__attribute__((noinline)) int signed_top(u64 x)
{
  u64 m = x | (1ull << 63);
  return (i64)m < 0;
}
/* reachable: the shift moves bits past bit 63 */
__attribute__((noinline)) int shl_out(u64 x)
{
  u64 m = (x & 0xFFFF) << 56;
  return m < (1ull << 56);
}
/* reachable: x & k == 0 bounds x by ~k, not tighter */
__attribute__((noinline)) int and_test(u64 x)
{
  if ((x & 0xFFFF000000000000ull) == 0)
    return x == 0x0000FFFFFFFFFFFFull;
  return 2;
}
/* reachable: x & k != 0 bounds x below by k's lowest bit only */
__attribute__((noinline)) int and_test_ne(u64 x)
{
  if ((x & 0xF0ull) != 0)
    return x == 0x10;
  return 2;
}
/* a phi of two arms, each with its own range */
__attribute__((noinline)) u64 phi_hull(u64 x, int f)
{
  u64 m = f ? (x & 0xFF) : (x >> 60);
  if (m > 0xFF)
    return 77;
  return m;
}
/* a variable shift whose count range includes 0 must keep the value */
__attribute__((noinline)) u64 shift_by(u64 x, int c)
{
  if (c >= 0 && c < 8)
  {
    u64 r = (x & 0xFF00) >> c;
    if (r == 0xFF00)
      return 5;
    return r;
  }
  return 0;
}
/* a 64-bit value truncated: the low word of a small value is the value */
__attribute__((noinline)) int trunc_small(u64 x)
{
  u64 m = x & 0x7FF;
  int lo = (int)m;
  if (lo < 0)
    return 77;
  return lo;
}

/* a join whose arms carry their own edge facts */
__attribute__((noinline)) int phi_edge32(int a, int b)
{
  int x;
  if (a > 0)
    x = a;
  else
    x = b & 7;
  if (x < 0)
    return 77;
  return x;
}
/* reachable: the arm without a fact lets x be negative */
__attribute__((noinline)) int phi_edge32_open(int a, int b)
{
  int x;
  if (a > 0)
    x = a;
  else
    x = b;
  return x < 0;
}
__attribute__((noinline)) u64 phi_edge64(u64 a, u64 b)
{
  u64 m;
  if (a < (1ull << 40))
    m = a;
  else
    m = b >> 30;
  if (m >= (1ull << 41))
    return 77;
  return m;
}

int main(void)
{
  u64 big = v_big, one = v_one, x = v_x;
  int c = v_c;
  printf("%llx %llx\n", mask_shift(x), mask_shift(big));
  printf("%llx %llx\n", implicit_bit_sum(x, big), implicit_bit_sum(0, 0));
  printf("%llx %llx %llx\n", guarded_sub(x, one), guarded_sub(one, x), guarded_sub(big, big));
  printf("%llx %llx %llx\n", variable_shift(big, 1), variable_shift(x, c), variable_shift(big, 63));
  printf("%d %d\n", wrap_add(big), wrap_add(0));
  printf("%d %d\n", unguarded_sub(one, 2 * one), unguarded_sub(2 * one, one));
  printf("%d %d\n", signed_top(0), signed_top(big));
  printf("%d %d\n", shl_out(0x100 * one), shl_out(one));
  printf("%d %d %d\n", and_test(0x0000FFFFFFFFFFFFull * one), and_test(one), and_test(big));
  printf("%d %d %d\n", and_test_ne(0x10 * one), and_test_ne(0x20 * one), and_test_ne(one));
  printf("%llx %llx\n", phi_hull(big, 1), phi_hull(big, 0));
  printf("%llx %llx %llx\n", shift_by(big, 0), shift_by(big, c - 8), shift_by(big, 7));
  printf("%d %d\n", trunc_small(big), trunc_small(one));
  printf("%d %d %d\n", phi_edge32(c, c), phi_edge32(-c, -c), phi_edge32_open(-c, -c));
  printf("%llx %llx\n", phi_edge64(x >> 20, big), phi_edge64(big, big));
  return 0;
}
