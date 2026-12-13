/* The "K" and "L" immediate constraints were rejected with
 * "error: unknown constraint 'K'" / "'L'": asm_compute_constraints accepts
 * them, but constraint_priority() in arm-thumb-asm.c had no case, so
 * asm_check_constraints() stopped at parse time and every -O level failed.
 * See docs/bugs/asm-constraint-k-l-unknown.md.
 * Cases 1-2 are the report's reproducers, unchanged (out/k3.c and out/k4.c). */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's k3.c reproducer, unchanged; ~(-1) = 0 is a modified
 * immediate, so GCC emits `and.w r0, r0, #0xffffffff`; expect 250 */
__attribute__((noinline)) int f_and_k(int a)
{
  int r;
  __asm__ volatile("and %0, %1, %2" : "=r"(r) : "r"(a), "K"(-1));
  return r;
}

/* case 2: the report's k4.c reproducer, unchanged; -(-5) = 5 is a valid
 * immediate, so GCC emits `sub.w r0, r0, #5`; expect 245 */
__attribute__((noinline)) int f_add_l(int a)
{
  int r;
  __asm__ volatile("add %0, %1, %2" : "=r"(r) : "r"(a), "L"(-5));
  return r;
}

#else
/* host fallback: same values without the ARM-only instructions */
__attribute__((noinline)) int f_and_k(int a) { return a & -1; }
__attribute__((noinline)) int f_add_l(int a) { return a + (-5); }
#endif

int main(void)
{
  printf("%d\n", f_and_k(250));
  printf("%d\n", f_add_l(250));
  return 0;
}