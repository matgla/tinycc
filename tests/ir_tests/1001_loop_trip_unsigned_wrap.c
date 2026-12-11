/* docs/bugs/loop-trip-count-ignores-unsigned-wrap.md
 *
 * compute_trip_count models (limit - init + step - 1) / step as the trip count,
 * but an unsigned counter whose last step passes UINT32_MAX wraps back below
 * the limit and the loop keeps going. Wrong at -O2/-Os (ssa:loop_unroll).
 */
#include <stdio.h>

/* Reproducer from the report: 86 * 0x03000001 > 2^32 - 1, so the counter wraps
 * past 0xff800000 and the real trip count is far larger than 86. */
__attribute__((noinline)) unsigned f(void)
{
  unsigned i = 0, s = 0;
  for (; i < 0xff800000u; i += 0x03000001u) s += 3;
  return s;
}

/* Same shape with a `<=` (UGT) exit: the counted exit value also wraps. */
__attribute__((noinline)) unsigned g(void)
{
  unsigned i = 0x01000000u, s = 0;
  for (; i <= 0xfeffffffu; i += 0x03000001u) s += 5;
  return s;
}

/* Non-wrapping unsigned loop with an immediate limit: the trip count stays
 * computable and the result must be right at every level. */
__attribute__((noinline)) unsigned h(void)
{
  unsigned i, s = 0;
  for (i = 0; i < 100u; i += 3u) s += 3;
  return s;
}

/* Signed loop: the unsigned wrap check must not touch it. */
__attribute__((noinline)) unsigned k(void)
{
  int i, s = 0;
  for (i = 0; i < 1000; i += 7) s += 1;
  return s;
}

int main(void)
{
  printf("%u\n%u\n%u\n%u\n", f(), g(), h(), k());
  return 0;
}