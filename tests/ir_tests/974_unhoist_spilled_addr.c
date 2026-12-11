/* A global's address (or a pool constant) parked in a register by the
 * address hoists and then spilled by the allocator goes back to being
 * materialized at each use (ra_unhoist_spilled_intervals / _addrs).  Every
 * function here keeps more values live across calls than there are
 * callee-saved registers, so a parked address loses its register; the
 * restored uses include loads, stores, an indexed store's base, a call
 * argument, a compare and a constant operand. */
#include <stdio.h>

unsigned ga, gb, gc, gtab[8];
unsigned acc = 1;

__attribute__((noinline)) unsigned f(unsigned x) { acc = acc * 31 + x; return x + 1; }

__attribute__((noinline)) unsigned pressure(unsigned a0, unsigned a1, unsigned a2, unsigned a3)
{
  unsigned v0 = f(a0), v1 = f(a1), v2 = f(a2), v3 = f(a3);
  unsigned v4 = f(v0 + v1), v5 = f(v2 + v3), v6 = f(v4 ^ v5), v7 = f(v6 + a0);
  ga += v0; gb += ga + v1; gc = gb ^ 0x9e3779b1u;
  f(ga);
  gtab[v0 & 7] = ga + gb;
  f(gb);
  ga += v2 * 0x85ebca6bu; gb += v3; gc += ga;
  f(gc);
  gtab[v1 & 7] += gc;
  if (ga > gb)
    f(ga - gb);
  ga ^= v4; gb ^= v5; gc ^= v6 + 0x9e3779b1u;
  f(gtab[v2 & 7]);
  return v0 + v1 + v2 + v3 + v4 + v5 + v6 + v7 + ga + gb + gc;
}

__attribute__((noinline)) unsigned loop_pressure(int n)
{
  unsigned s0 = 1, s1 = 2, s2 = 3, s3 = 4, s4 = 5, s5 = 6, s6 = 7, s7 = 8;
  for (int i = 0; i < n; i++) {
    s0 += gtab[i & 7] + ga;
    s1 ^= s0 + gb;
    s2 += s1 * gc;
    s3 -= s2 ^ ga;
    s4 += f(s3) + gb;
    s5 ^= s4 + gtab[(i + 3) & 7];
    s6 += s5 * 0x01000193u;
    s7 ^= s6 + gc;
    gtab[i & 7] = s7;
  }
  return s0 + s1 + s2 + s3 + s4 + s5 + s6 + s7;
}

int main(void)
{
  unsigned r = pressure(1, 2, 3, 4);
  printf("%u %u %u %u %u\n", r, ga, gb, gc, acc);
  r = loop_pressure(20);
  printf("%u %u %u %u\n", r, gtab[0], gtab[7], acc);
  return 0;
}
