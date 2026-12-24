/* slot_const_store_fold must not fold a byte store into an earlier constant
 * word store across a read of that word through a pointer: the slot's address
 * was taken, so the read may see the word as it was before the byte store.
 * Wrong at -O1/-O2/-Os (the read saw the folded byte), correct at -O0. */
#include <stdio.h>

__attribute__((noinline)) unsigned f(int sel, unsigned *o)
{
  union { unsigned w; unsigned char b[4]; } u;
  unsigned *p = sel ? &u.w : o;
  u.w = 0x11223344;
  unsigned r = *p;
  u.b[0] = 5;
  return r * 1000u + u.w;
}

/* Zero word store, two reads through the same pointer around the byte store. */
__attribute__((noinline)) unsigned g(int sel, unsigned *o)
{
  union { unsigned w; unsigned char b[4]; } s;
  unsigned *p = sel ? &s.w : o;
  s.w = 0;
  unsigned r1 = *p;
  s.b[0] = 6;
  unsigned r2 = *p;
  return r1 + r2 * 100u + s.b[0];
}

int main(void)
{
  unsigned o = 7;
  printf("%u %u\n", f(1, &o), f(0, &o));
  printf("%u %u\n", g(1, &o), g(0, &o));
  return 0;
}
