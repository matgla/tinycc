/* docs/bugs/asm-add-pc-register-rejected.md:
 * `add pc, rm` (the 16-bit T2 register branch, used in jump tables) must be
 * encoded as ADD <Rdn>, <Rm> instead of being misrouted to the adr alias,
 * which demands an immediate second operand. The adr alias applies only when
 * the third operand is an immediate (add rd, pc, #imm). GNU as assembles the
 * two-operand form and the three-operand form `add pc, pc, rm` to the same
 * T2 halfword; `add r0, pc, rm` (Rd != Rn with Rn = PC) stays an error. */
#include <stdio.h>

/* Report's reproducer unchanged: with r2 = 0, `add pc, r2` lands on the
 * following `nop`, so `mov %0, %1` still runs and r = a. */
__attribute__((noinline)) static int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("mov r2, #0\n\t" "add pc, r2\n\t" "nop\n\t" "mov %0, %1" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
#else
  r = a;
#endif
  return r;
}

/* The three-operand form with Rn = PC: the same T2 halfword. */
__attribute__((noinline)) static int g(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("mov r2, #0\n\t" "add pc, pc, r2\n\t" "nop\n\t" "mov %0, %1" : "=&r"(r) : "r"(a) : "r2", "r3", "cc");
#else
  r = a;
#endif
  return r;
}

/* Neighbouring shape that must keep working: the adr alias itself
 * (add rd, pc, #imm) still assembles as ADR; its result is the 4-aligned PC
 * of the instruction after the add, hence non-zero and 4-aligned. */
__attribute__((noinline)) static int adr_alias(int a)
{
  int r;
#ifdef __arm__
  int pc0;
  __asm__ volatile("add %0, pc, #0" : "=&r"(pc0));
  r = a + ((pc0 != 0) && (pc0 & 3) == 0);
#else
  r = a + 1;
#endif
  return r;
}

int main(void)
{
  printf("%d %d %d\n", f(7), g(13), adr_alias(0));
  return 0;
}