#include <stdio.h>

/* docs/bugs/asm-teq-register-form-rejected.md: the register form of
 * `teq Rn, Rm` was rejected with "immediate out of range or invalid operand
 * combination": thumb_generate_opcode_for_data_processing used the immediate
 * encoder th_teq_imm for TOK_ASM_teq unconditionally and never tested the
 * kind of the third operand, so the register encoder th_teq_reg stayed
 * unused. The unfixed compiler fails to compile this file at every -O level. */

/* the report's reproducer, unchanged: `teq %1, %2` in register form, then
 * the ite/moveq/movne block. On the unfixed compiler the compile fails;
 * fixed, it prints 1 for equal operands and 0 for unequal ones. */
__attribute__((noinline)) int same(int a, int b)
{
  int r;
#ifdef __arm__
  __asm__ volatile("teq %1, %2\n\tite eq\n\tmoveq %0, #1\n\tmovne %0, #0" : "=r"(r) : "r"(a), "r"(b) : "cc");
#else
  __asm__ volatile("cmpl %2, %1\n\tjne 1f\n\tmovl $1, %0\n\tjmp 2f\n1: movl $0, %0\n2:" : "=r"(r) : "r"(a), "r"(b) : "cc");
#endif
  return r;
}

/* neighbouring case the fix must keep: the immediate form `teq Rn, #imm`
 * used th_teq_imm before the fix and must still use it after. */
__attribute__((noinline)) int teq_imm(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("teq %1, #5\n\tite eq\n\tmoveq %0, #1\n\tmovne %0, #0" : "=r"(r) : "r"(a) : "cc");
#else
  __asm__ volatile("cmpl $5, %1\n\tjne 1f\n\tmovl $1, %0\n\tjmp 2f\n1: movl $0, %0\n2:" : "=r"(r) : "r"(a) : "cc");
#endif
  return r;
}

int main(void)
{
  printf("%d\n", same(5, 5));
  printf("%d\n", same(5, 6));
  printf("%d\n", teq_imm(5));
  printf("%d\n", teq_imm(6));
  return 0;
}