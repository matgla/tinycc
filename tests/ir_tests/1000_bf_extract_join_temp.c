/* Reading a bit-field back: an extract through a ?: join must not follow the nearest
 * def of a two-def temp into one arm's OR (docs/bugs/bf-extract-join-temp-other-def.md).
 * The report's reproducer below is unchanged; m2/m3/t6 are the sibling shapes it
 * lists; g1/g2 are single-def shapes the fix must keep folding. */
#include <stdio.h>

struct S { unsigned a, b; };

/* m1: the report's reproducer (SHR shape) */
__attribute__((noinline)) unsigned m1(struct S s, unsigned x, unsigned y, unsigned z, int c)
{
  struct S t = s;
  unsigned w = t.b;
  return ((c ? (((y & 0xfffu) << 4) | (x & 0xfu)) : (z & 0xffffu)) >> 4) + w;
}

/* m2: the AND shape */
__attribute__((noinline)) unsigned m2(struct S s, unsigned x, unsigned y, unsigned z, int c)
{
  struct S t = s;
  unsigned w = t.b;
  return ((c ? ((y & 0xffu) | (x & 0xf00u)) : (z & 0xfff)) & 0xffu) + w;
}

/* m3: the same join behind the outer SHL */
__attribute__((noinline)) unsigned m3(struct S s, unsigned x, unsigned y, unsigned z, int c)
{
  struct S t = s;
  unsigned w = t.b;
  return (((c ? (((y & 0xfffu) << 4) | (x & 0xfu)) : (z & 0xffffu)) << 2) >> 6) + w;
}

/* t6: both arms are ORs of the same shape with different operands */
__attribute__((noinline)) unsigned t6(struct S s, unsigned x, unsigned y, unsigned x2, unsigned y2, int c)
{
  struct S t = s;
  unsigned w = t.b;
  return ((c ? (((y & 0xfffu) << 4) | (x & 0xfu)) : (((y2 & 0xfffu) << 4) | (x2 & 0xfu))) >> 4) + w;
}

/* single-def shapes: no join, the extract fold must still fire and be right */
__attribute__((noinline)) unsigned g1(unsigned x, unsigned y)
{
  return (((y & 0xfffu) << 4) | (x & 0xfu)) >> 4;
}

__attribute__((noinline)) unsigned g2(unsigned x, unsigned y)
{
  return ((y & 0xffu) | (x & 0xf00u)) & 0xffu;
}

int main(void)
{
  struct S s;
  s.a = 1u;
  s.b = 2u;
  printf("%u\n", m1(s, 0xabu, 0x1234u, 0xbeefu, 0));
  printf("%u\n", m1(s, 0xabu, 0x1234u, 0xbeefu, 1));
  printf("%u\n", m1(s, 0x7u, 0xabcu, 0xffffu, 0));
  printf("%u\n", m1(s, 0x7u, 0xabcu, 0xffffu, 1));
  printf("%u\n", m2(s, 0xabu, 0x1234u, 0xbeefu, 0));
  printf("%u\n", m2(s, 0xabu, 0x1234u, 0xbeefu, 1));
  printf("%u\n", m2(s, 0x7u, 0xabcu, 0xffffu, 0));
  printf("%u\n", m2(s, 0x7u, 0xabcu, 0xffffu, 1));
  printf("%u\n", m3(s, 0xabu, 0x1234u, 0xbeefu, 0));
  printf("%u\n", m3(s, 0xabu, 0x1234u, 0xbeefu, 1));
  printf("%u\n", m3(s, 0x7u, 0xabcu, 0xffffu, 0));
  printf("%u\n", m3(s, 0x7u, 0xabcu, 0xffffu, 1));
  printf("%u\n", t6(s, 0xabu, 0x1234u, 0x7u, 0xabcu, 0));
  printf("%u\n", t6(s, 0xabu, 0x1234u, 0x7u, 0xabcu, 1));
  printf("%u\n", t6(s, 0x7u, 0xabcu, 0xabu, 0x1234u, 0));
  printf("%u\n", t6(s, 0x7u, 0xabcu, 0xabu, 0x1234u, 1));
  printf("%u\n", g1(0xabu, 0x1234u));
  printf("%u\n", g1(0x7u, 0xabcu));
  printf("%u\n", g2(0xabu, 0x1234u));
  printf("%u\n", g2(0x7u, 0xabcu));
  return 0;
}