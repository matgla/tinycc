/* docs/bugs/asm-input-marker-symref-not-rebuilt.md
 *
 * An inline asm "r" input whose ASM_INPUT marker was folded to a symbol
 * address by const_var_prop must be rebuilt from the marker: the saved SValue
 * still names the vreg of the original operand, whose definition is gone, so
 * the operand is loaded from a register or slot nobody wrote. */
#include <stdio.h>

#ifdef __TINYC__
#define MOV(o, i) __asm__ volatile("mov %0, %1" : "=r"(o) : "r"(i))
#else
#define MOV(o, i) __asm__ volatile("mov %1, %0" : "=r"(o) : "r"(i))
#endif

unsigned g = 10;

/* The report's reproducer (out/asm_sym_marker2.c), unchanged. */
__attribute__((noinline)) unsigned z1(unsigned seed)
{
  unsigned *p = &g;
  unsigned *o;
  MOV(o, p);
  return *o + seed;
}

/* out/asm_sym_marker.c: a pointer derived from a symbol address (want 38). */
unsigned gv[4] = {10, 20, 30, 40};

__attribute__((noinline)) unsigned z2(unsigned seed)
{
  unsigned *p = &gv[1];
  unsigned *q = p + 1;
  unsigned *o;
  MOV(o, q);
  return *o + seed;
}

/* out/y2.c: a string literal held in a variable (want 99). */
__attribute__((noinline)) unsigned y4(unsigned seed)
{
  const char *s = "abc";
  const char *o;
  MOV(o, s);
  return o[1] + seed;
}

/* Neighbouring cases that are correct today and must stay correct: the
 * symbol address given directly (no local to propagate), a plain parameter
 * input, and a copy propagated into the marker (another vreg). */
__attribute__((noinline)) unsigned direct(unsigned seed)
{
  unsigned *o;
  MOV(o, &g);
  return *o + seed;
}

__attribute__((noinline)) unsigned plain(unsigned *q, unsigned seed)
{
  unsigned *o;
  MOV(o, q);
  return *o + seed;
}

__attribute__((noinline)) unsigned copy(unsigned *q, unsigned seed)
{
  unsigned *c = q; /* copy-propagated into the marker: another vreg */
  unsigned *o;
  MOV(o, c);
  return *o + seed;
}

int main(void)
{
  printf("%u\n", z1(8));
  printf("%u\n", z2(8));
  printf("%u\n", y4(1));
  printf("%u\n", direct(8));
  printf("%u\n", plain(&g, 8));
  printf("%u\n", copy(&g, 8));
  return 0;
}