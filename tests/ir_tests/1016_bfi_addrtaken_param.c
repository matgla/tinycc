/* Regression for docs/bugs/bfi-insert-reads-param-after-store-through-its-address.md:
 * bitfield_insert_to_bfi moved the read of an address-taken parameter from the AND
 * to the OR, past the call that writes the parameter through its address. */
#include <stdio.h>

__attribute__((noinline)) unsigned setp(unsigned *p, unsigned x) { *p = 0xFFFFFFFFu; return x; }
__attribute__((noinline)) void setz(unsigned *p) { *p = 0u; }
__attribute__((noinline)) unsigned side(unsigned x) { return x & 0xFFu; }

/* The report's reproducer (b1.c), unchanged: tcc -O1/-O2/-Os printed fffffcdf. */
__attribute__((noinline)) unsigned f(unsigned w, unsigned v)
{
  unsigned *p = &w;
  return (w & 0xFFFFF00Fu) | ((setp(p, v) & 0xFFu) << 4);
}

/* The report's second shape (b7): no shift, field at bit 0. */
__attribute__((noinline)) unsigned g(unsigned w, unsigned v)
{
  unsigned *p = &w;
  return (w & 0xFFFFFF00u) | (setp(p, v) & 0xFFu);
}

/* Control: a store through the address between the AND and the OR (sequenced). */
__attribute__((noinline)) unsigned store_between(unsigned w, unsigned v)
{
  unsigned *p = &w;
  unsigned a = w & 0xFFFFF00Fu;
  setz(p);
  return a | ((v & 0xFFu) << 4);
}

/* Control: the store comes after the OR - the pass may still fire and stay correct. */
__attribute__((noinline)) unsigned after(unsigned w, unsigned v)
{
  unsigned *p = &w;
  unsigned r = (w & 0xFFFFF00Fu) | ((v & 0xFFu) << 4);
  setz(p);
  return r;
}

/* Control: the word is not address-taken - a call in between cannot write it. */
__attribute__((noinline)) unsigned plain(unsigned w, unsigned v)
{
  return (w & 0xFFFFF00Fu) | ((side(v) & 0xFFu) << 4);
}

/* Control: the AND result goes through a local (VAR) - the pass does not take it. */
__attribute__((noinline)) unsigned viavar(unsigned w, unsigned v)
{
  unsigned *p = &w;
  unsigned t = w & 0xFFFFF00Fu;
  return t | ((setp(p, v) & 0xFFu) << 4);
}

int main(void)
{
  printf("%08x\n", f(0x12345678u, 0xABCDu));
  printf("%08x\n", g(0x12345678u, 0xABCDu));
  printf("%08x\n", store_between(0x12345678u, 0xABCDu));
  printf("%08x\n", after(0x12345678u, 0xABCDu));
  printf("%08x\n", plain(0x12345678u, 0xABCDu));
  printf("%08x\n", viavar(0x12345678u, 0xABCDu));
  return 0;
}