#include <stdio.h>

struct w3 { unsigned a, b, c; };

__attribute__((noinline)) unsigned u3(unsigned k, struct w3 s, unsigned m)
{
  return k * 7u + s.a * 100000u + s.b * 1000u + s.c * 10u + m;
}

/* The report's exact reproducer: a second *q after the second struct.
 * ssa:cprop's load_redundant fold is fixed, but the #99 store is also
 * dropped by ssa:dce (dce-overwrite-stores-misses-read-of-addrtaken-param)
 * and by ssa:ptr_store_dse (ptr-store-dse-misses-read-of-addrtaken-param),
 * so this stays wrong until those two are fixed. */
__attribute__((noinline)) unsigned e2(unsigned x, unsigned y, unsigned z)
{
  unsigned *q = &x;
  struct w3 s = {x, y, z};
  *q = 99;
  struct w3 t = {x, y, z};
  *q = 5;
  return u3(x, s, 1) * 3u + u3(x, t, 2);
}

int main(void)
{
  printf("%u\n", e2(1, 2, 3));
  return 0;
}
