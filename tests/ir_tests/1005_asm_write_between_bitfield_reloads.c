#include <stdio.h>

/* docs/bugs/asm-write-between-bitfield-reloads.md: ssa_cmp_values_bitfield
 * declares two reloads of one global bit-identical unless a memory write sits
 * between them; ssa_no_write_between only knew the five STORE/CALL opcodes, so
 * an inline asm with a "memory" clobber writing the global between the two
 * loads was missed and the CMP folded to a constant. */

unsigned g = 0xFFFFFFFFu;
unsigned h = 0xFFFFFFFFu;

__attribute__((noinline)) int f(void)
{
  unsigned a = g;
  a = a >> 3;
#ifdef __TINYC__
  asm volatile("movs r1, #0\n str r1, [%0]" : : "r"(&g) : "memory", "r1");
#else
  asm volatile("movl $0, (%0)" : : "r"(&g) : "memory");
#endif
  unsigned b = g;
  b = b >> 3;
  return a == b;
}

/* Neighbour the fix must keep: the asm between the two reloads writes a
 * different object, so g is unchanged and the extracts are still equal (1). */
__attribute__((noinline)) int f_other_object(void)
{
  unsigned a = g;
  a = a >> 3;
#ifdef __TINYC__
  asm volatile("movs r1, #0\n str r1, [%0]" : : "r"(&h) : "memory", "r1");
#else
  asm volatile("movl $0, (%0)" : : "r"(&h) : "memory");
#endif
  unsigned b = g;
  b = b >> 3;
  return a == b;
}

int main(void)
{
  printf("%d %d\n", f(), f_other_object());
  return 0;
}