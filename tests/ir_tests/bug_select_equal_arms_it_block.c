/* A SELECT is an ITE with one instruction for each arm.  The second was left
 * out when the first had just loaded the same slot, symbol or constant into
 * the same register, and the instruction after the SELECT became conditional.
 * Nor does a conditional load tell what its register holds afterwards. */
#include <stdio.h>
#define NI __attribute__((noinline))

int s, g, h, g1 = 1, g2 = 2;
NI int slot(int c, int x) { int *a = &x; s = a == 0; return c ? x : x; }
NI int slot_cmp(int c, int x) { int *a = &x; s = a == 0; if ((c ? x : x) > 1) return 3; return 4; }
NI int nested(int c, int x) { int y = 7; if (c) { if (x) y = x; else y = x; } return y; }
NI int in_switch(int c, int x) { int y = 7; switch (c) { case 0: if (x) y = x; else y = x; break; case 1: break; } return y; }
NI int after_ne(int c) { int *p = c ? &g : &h; return p == &g; }
NI int after_eq(int c) { int *p = c ? &g : &h; return p == &h; }
NI int *same_sym(int c) { if (c == 0) return &g1; if (c == 1) return &g2; return &g2; }
NI unsigned same_const(unsigned c, unsigned x) { unsigned r = c ? 0x12345678u : 0x12345678u; return r ^ x; }
NI unsigned const_after(unsigned c, unsigned x) { unsigned r = c ? 0x12345678u : 0x9abcdef1u; return (r ^ x) + 0x12345678u + (x ^ 0x9abcdef1u); }

/* from the fuzzer, seed 6338: the next literal load was the one swallowed */
NI unsigned fuzz(unsigned pa, unsigned pb)
{
  unsigned lr = pb;
  lr = (((3895509535u ^ lr) & 1u) ? pa : ((1705556354u & 1u) ? 3446439875u : pa)) | 396429743u;
  if (~(pb | 0u) & 1u) lr += lr;
  return lr ^ pa;
}

int main(void)
{
  for (int c = 0; c < 2; c++)
    printf("%d %d %d %d %d %d\n", slot(c, 5), slot_cmp(c, 5), nested(c, 5), in_switch(c, 5), after_ne(c), after_eq(c));
  printf("%d %d %d\n", same_sym(0) == &g1, same_sym(1) == &g2, same_sym(2) == &g2);
  for (unsigned c = 0; c < 2; c++)
    printf("%x %x %x\n", same_const(c, 3), const_after(c, 3), fuzz(1006542854u, 2802662088u + c));
  return 0;
}
