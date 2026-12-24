/* A 64-bit constant that reaches an inline-asm input through a matching
 * constraint must get its whole register pair; when the register pool has no
 * free pair the constraint solver must say so.  Taking a single register for
 * such an operand loads only the low word and leaves the high half as
 * whatever the neighbouring register holds -- the miscompile the pair
 * reservation exists to prevent (docs/bugs/asm-input-int64-immediate-loses-high-word.md).
 * The same holds when the output's register is fixed by a register variable
 * and its neighbour is taken.
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#if defined PAIR_NO_FREE

/* The finding's case: the clobber list occupies r0..r7, so the 64-bit
 * constant matching a 64-bit output has no free (reg, reg+1). */
__attribute__((noinline)) long long no_free_pair(int n)
{
  long long o2;
  asm volatile("" : "=r"(o2) : "0"(0x100000005LL) : "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7");
  return o2 + n;
}

#elif defined PAIR_FIXED_REG

/* The same shape with the output's register fixed by a register variable:
 * the user's register cannot move and its neighbour r8 is taken, so the
 * pair cannot be made. */
__attribute__((noinline)) long long fixed_reg_no_pair(int n)
{
  register long long o __asm("r7");
  o = n;
  asm volatile("" : "=r"(o) : "0"(0x100000005LL) : "r8");
  return o + n;
}

#endif

int pair_error_sentinel(void)
{
  int after = ; /* the second, independent error: a compiler that crashes or
                   stops at the first one never prints this line */
  return after;
}

int main(void) { return 0; }
