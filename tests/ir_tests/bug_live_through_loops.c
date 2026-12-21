/* A value live through loops that never read it gives up its register to the
 * constants they read on every trip, and is reloaded behind them; and sums that
 * wait for their stores sink to them.  The shapes are in asm/live_through_loops.c. */
#include "asm/live_through_loops.c"
#include <stdio.h>

static void show(const char *what, const struct ctx *c, unsigned r)
{
  unsigned h = 0;
  for (int i = 0; i < 16; i++) h = h * 31 + c->data[i];
  printf("%s %08x %08x %08x %08x %08x %08x %08x\n", what, c->digest[0], c->digest[1], c->digest[2], c->digest[3],
         c->digest[4], h, r);
}

int main(void)
{
  struct ctx c = {{0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u}, {0x61626380u}};
  c.data[15] = 24;
  rounds(&c); /* SHA-0 of "abc" */
  show("sha0", &c, 0);
  for (int n = 0; n < 5; n++) {
    unsigned r = rounds_n(&c, n * 5, 250 + n);
    show("n", &c, r);
  }
  for (int n = 0; n < 4; n++) {
    unsigned r = rounds_nested(&c, n * 3);
    show("nested", &c, r);
  }
  struct words s = sums(-3);
  for (int i = 0; i < 16; i++) printf("%d%c", s.v[i], i == 15 ? '\n' : ' ');
  return 0;
}
