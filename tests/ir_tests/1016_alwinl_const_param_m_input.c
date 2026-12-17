/* docs/bugs/asm-m-input-inline-constant-param-becomes-immediate.md:
 * an always_inline function called with a constant argument had its "m"
 * (memory) asm input naming the parameter replaced by the constant itself,
 * so the template printed an immediate where an address belongs and the
 * assembler stopped with "bad expression syntax" at -O1/-O2/-Os.  The memory
 * constraint must keep the operand an lvalue with an address at every level. */
#include <stdio.h>

/* the report's reproducer, unchanged */
static inline __attribute__((always_inline)) int rd(int v)
{
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(v));
  return r;
}

/* neighbour: one "m" input with a constant argument and one with a runtime
 * argument in the same asm, and the constant one twice */
static inline __attribute__((always_inline)) int rd2(int a, int b)
{
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(a), "m"(b));
  return r;
}

int main(void)
{
  int x = 9;
  printf("%d\n", rd(5));   /* 5: constant argument through an "m" input */
  printf("%d\n", rd2(5, x)); /* 5: constant + runtime "m" inputs together */
  printf("%d\n", rd(x));   /* 9: runtime argument (already worked) */
  return 0;
}
