/* neg, negs and cpy are GNU as unified-syntax aliases with a fixed two-operand
 * spelling: `neg{,s} Rd, Rm` (rsb{,s} Rd, Rm, #0) and `cpy Rd, Rm` (mov).  A
 * third operand reached the encoder through the implicit-destination duplication
 * that `thumb_data_processing_opcode` does for `adds Rd, #imm`-style forms, so
 * the alias silently assembled another instruction: `neg r0, r1, r2` emitted
 * `rsb r0, r2, #0` (the value of the *third* operand) and `cpy r0, r1, r2`
 * emitted `mov r1, r2`, leaving the output operand unwritten.  GNU as refuses
 * all three ("garbage following instruction"); the fix refuses them the same
 * way (docs/bugs/asm-neg-negs-cpy-mnemonics-unknown.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#if defined NEG_THIRD_REG

/* The finding's case: the third operand must not become the source register. */
__attribute__((noinline)) int neg_third(int a, int b)
{
  int r;
  __asm__ volatile("neg %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}

#elif defined NEGS_THIRD_REG

__attribute__((noinline)) int negs_third(int a, int b)
{
  int r;
  __asm__ volatile("negs %0, %1, %2" : "=r"(r) : "r"(a), "r"(b) : "cc");
  return r;
}

#elif defined CPY_THIRD_REG

/* The same through the mov case cpy shares: `mov r1, r2`, and r never written. */
__attribute__((noinline)) int cpy_third(int a, int b)
{
  int r;
  __asm__ volatile("cpy %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
  return r;
}

#endif

/* Without any of the tags above the file is inert; the sentinel belongs to the
 * cases only, so that the harness's code-size pass still compiles it. */
#if defined NEG_THIRD_REG || defined NEGS_THIRD_REG || defined CPY_THIRD_REG
int alias_arity_error_sentinel(void)
{
  int after = ; /* the second, independent error: a compiler that crashes or
                   stops at the first one never prints this line */
  return after;
}
#endif

int main(void) { return 0; }
