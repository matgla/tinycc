/* ra:struct_arg_split forwarded a by-value struct argument from the value a
 * word was stored with, but a later argument's evaluation redefined that vreg
 * before the CALL read the PARAM: `use(1, s, x++)` passed s.a as the advanced
 * x (-O1/-O2/-Os gave 10303023 for f(2, 3), 10203023 expected).  The PARAM's
 * source is read when the call is lowered, so the stored vreg must be unchanged
 * up to the CALL, not just up to the PARAM. */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif
struct w2 { unsigned a, b; };
__attribute__((noinline)) unsigned use(unsigned k, struct w2 s, unsigned m)
{
  return k * 1000000u + s.a * 10000u + s.b * 100u + m;
}
__attribute__((noinline)) unsigned f(unsigned x, unsigned y)
{
  struct w2 s = {x, y};
  unsigned r = use(1, s, x++);
  return r * 10u + x;
}
/* The later argument advances the vreg of the struct's second word: the same
 * read-at-the-CALL shape for word b. */
__attribute__((noinline)) unsigned g(unsigned x, unsigned y)
{
  struct w2 s = {x, y};
  unsigned r = use(1, s, y++);
  return r * 10u + y;
}
/* The later argument only touches an unrelated vreg: the split stays valid. */
__attribute__((noinline)) unsigned h(unsigned x, unsigned y)
{
  struct w2 s = {x, y};
  unsigned z = 7;
  unsigned r = use(1, s, z++);
  return r * 10u + x + z;
}
int main(void)
{
  printf("%u\n", f(2, 3));
  printf("%u\n", g(2, 3));
  printf("%u\n", h(2, 3));
  return 0;
}