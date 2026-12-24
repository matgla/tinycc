/* docs/bugs/asm-negated-immediate-alias-rejected.md — the addw/subw branch.
 *
 * The wide-only spellings must take the same complementary-instruction retry
 * as the plain ones: arm-none-eabi-as -mcpu=cortex-m33 assembles
 *
 *   addw r0, r1, #-8   ->  subw r0, r1, #8
 *   subw r0, r1, #-8   ->  addw r0, r1, #8
 *   addw r3, sp, #-8   ->  subw r3, sp, #8
 *
 * while armv8m-tcc stopped with "instruction cannot be encoded".  A positive
 * immediate must still be encoded with the written mnemonic. */
#include <stdio.h>

__attribute__((noinline)) static int addw_neg(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("addw %0, %1, #-8" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a - 8;
#endif
  return r;
}

__attribute__((noinline)) static int subw_neg(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("subw %0, %1, #-8" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a + 8;
#endif
  return r;
}

/* The SP form with Rd != SP: `addw %0, sp, #-8` puts sp - 8 in the output,
 * so the difference against the saved sp is 8. */
__attribute__((noinline)) static int addw_sp_neg(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("mov r2, sp\n\t"
                   "addw %0, sp, #-8\n\t"
                   "sub %0, r2, %0"
                   : "=&r"(r)
                   :
                   : "r2", "cc");
#else
  r = 8;
#endif
  return a + r;
}

/* Group 2 shape: an immediate the written mnemonic holds stays as written. */
__attribute__((noinline)) static int keep_addw(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("addw %0, %1, #4095" : "=&r"(r) : "r"(a) : "cc");
#else
  r = a + 4095;
#endif
  return r;
}

int main(void)
{
  printf("%d\n", addw_neg(1000));
  printf("%d\n", subw_neg(1000));
  printf("%d\n", addw_sp_neg(0));
  printf("%d\n", keep_addw(1000));
  return 0;
}
