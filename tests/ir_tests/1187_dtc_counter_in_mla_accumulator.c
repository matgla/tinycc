#include <stdio.h>
__attribute__((noinline)) unsigned f(unsigned n, unsigned x, unsigned y)
{ unsigned s = 0;
  if (n >= 4) { do { s += x * y + n; s ^= x; n -= 4; } while (n >= 4); }
  return s; }
/* the product changes each round, so it stays an MLA in the body */
__attribute__((noinline)) unsigned g(unsigned n, const unsigned *p, unsigned y)
{ unsigned s = 0;
  if (n >= 4) { do { s ^= *p++ * y + n; n -= 4; } while (n >= 4); }
  return s; }
__attribute__((noinline)) unsigned h(unsigned n, unsigned x, unsigned y)
{ unsigned s = 1;
  if (n >= 4) { do { x = s * y + n; s ^= x; n -= 4; } while (n >= 4); }
  return s; }
__attribute__((noinline)) int k(int n, int x, int y)
{ int s = 1;
  for (; n >= 3; n -= 3) { s = s * x + n; y ^= s; }
  return s + y; }
/* the read after the loop, through the accumulator */
__attribute__((noinline)) unsigned m(unsigned n, unsigned x, unsigned y)
{ unsigned s = 0;
  while (n >= 4) { s += x; n -= 4; }
  return s * y + n; }
int main(void)
{ unsigned a[8] = {3, 1, 4, 1, 5, 9, 2, 6};
  printf("%u %u %u\n", f(20, 3, 5), f(3, 3, 5), f(13, 7, 9));
  printf("%u %u %u\n", g(20, a, 5), g(3, a, 5), g(13, a, 9));
  printf("%u %u %u\n", h(20, 3, 5), h(3, 3, 5), h(13, 7, 9));
  printf("%d %d %d\n", k(20, 3, 5), k(2, 3, 5), k(13, 7, 9));
  printf("%u %u %u\n", m(20, 3, 5), m(3, 3, 5), m(13, 7, 9));
  return 0; }
