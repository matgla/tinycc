/* Data-processing instructions whose operands must be registers must
 * reject immediates, VFP registers and SP/PC, and `bfc` must take two
 * immediates that fit the field, as GNU as does.  The encoder used to
 * read `ops[i].reg` unchecked -- the low byte of an immediate, or the
 * union member of another operand kind -- so `sdiv r0, r1, #4` assembled
 * as `sdiv r0, r1, r4`, `clz r0, #4` as `clz r0, r4` (the existing check
 * tested ops[0]/ops[1] but the instruction encodes ops[1]/ops[2]),
 * `sub r0, r1, s0` fell through into `sxtb`, and `bfc r0, #28, #8`
 * wrapped its width.  `mul`/`sdiv`/`udiv` also ignored a shift operand.
 * Each case below is one fatal diagnostic
 * (docs/bugs/asm-data-processing-operand-kind-unchecked.md).
 *
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#if defined DP_SDIV_IMM
void dp_case(void)
{
  __asm__ volatile("sdiv r0, r1, #4");
}
#elif defined DP_CLZ_IMM
void dp_case(void)
{
  __asm__ volatile("clz r0, #4");
}
#elif defined DP_RBIT_IMM
void dp_case(void)
{
  __asm__ volatile("rbit r0, #3");
}
#elif defined DP_REV16_IMM
void dp_case(void)
{
  __asm__ volatile("rev16 r0, #2");
}
#elif defined DP_REVSH_IMM
void dp_case(void)
{
  __asm__ volatile("revsh r0, #2");
}
#elif defined DP_REV_IMM
void dp_case(void)
{
  __asm__ volatile("rev r0, #2");
}
#elif defined DP_UADD8_IMM
void dp_case(void)
{
  __asm__ volatile("uadd8 r0, r1, #2");
}
#elif defined DP_UDIV_IMM
void dp_case(void)
{
  __asm__ volatile("udiv r0, r1, #2");
}
#elif defined DP_USUB8_IMM
void dp_case(void)
{
  __asm__ volatile("usub8 r0, r1, #2");
}
#elif defined DP_SEL_IMM
void dp_case(void)
{
  __asm__ volatile("sel r0, r1, #2");
}
#elif defined DP_SXTB_IMM
void dp_case(void)
{
  __asm__ volatile("sxtb r0, #3");
}
#elif defined DP_SXTH_IMM
void dp_case(void)
{
  __asm__ volatile("sxth r0, #3");
}
#elif defined DP_UXTB_IMM
void dp_case(void)
{
  __asm__ volatile("uxtb r0, #3");
}
#elif defined DP_UXTH_IMM
void dp_case(void)
{
  __asm__ volatile("uxth r0, #3");
}
#elif defined DP_SDIV_PC
void dp_case(void)
{
  __asm__ volatile("sdiv r0, r1, pc");
}
#elif defined DP_SDIV_SP
void dp_case(void)
{
  __asm__ volatile("sdiv r0, r1, sp");
}
#elif defined DP_UDIV_SP
void dp_case(void)
{
  __asm__ volatile("udiv r0, r1, sp");
}
#elif defined DP_CLZ_SP
void dp_case(void)
{
  __asm__ volatile("clz r0, sp");
}
#elif defined DP_CLZ_PC
void dp_case(void)
{
  __asm__ volatile("clz r0, pc");
}
#elif defined DP_REV_PC
void dp_case(void)
{
  __asm__ volatile("rev r0, pc");
}
#elif defined DP_SXTB_PC
void dp_case(void)
{
  __asm__ volatile("sxtb r0, pc");
}
#elif defined DP_MUL_SP
void dp_case(void)
{
  __asm__ volatile("mul r0, sp, r1");
}
#elif defined DP_MUL_IMM
void dp_case(void)
{
  __asm__ volatile("mul r0, r1, #2");
}
#elif defined DP_SDIV_VREG
void dp_case(void)
{
  __asm__ volatile("sdiv r0, r1, s0");
}
#elif defined DP_MUL_SHIFT
void dp_case(void)
{
  __asm__ volatile("mul r0, r1, r2, lsl #1");
}
#elif defined DP_SDIV_SHIFT
void dp_case(void)
{
  __asm__ volatile("sdiv r0, r1, r2, lsl #1");
}
#elif defined DP_SUB_VREG
void dp_case(void)
{
  __asm__ volatile("sub r0, r1, s0");
}
#elif defined DP_ADD_IMM_RN
void dp_case(void)
{
  __asm__ volatile("add r0, #1, r1");
}
#elif defined DP_SUB_IMM_RN
void dp_case(void)
{
  __asm__ volatile("sub r0, #1, r1");
}
#elif defined DP_BFC_REG_WIDTH
void dp_case(void)
{
  __asm__ volatile("bfc r0, #4, r3");
}
#elif defined DP_BFC_REG_LSB
void dp_case(void)
{
  __asm__ volatile("bfc r0, r3, #4");
}
#elif defined DP_BFC_WRAP
void dp_case(void)
{
  __asm__ volatile("bfc r0, #28, #8");
}
#elif defined DP_BFC_WIDTH0
void dp_case(void)
{
  __asm__ volatile("bfc r0, #4, #0");
}
#endif

/* Without any of the tags above the file is inert; the sentinel belongs to
 * the cases only, so that the harness's code-size pass still compiles it. */
#if defined DP_SDIV_IMM || defined DP_CLZ_IMM || defined DP_RBIT_IMM || defined DP_REV16_IMM || \
    defined DP_REVSH_IMM || defined DP_REV_IMM || defined DP_UADD8_IMM || defined DP_UDIV_IMM || \
    defined DP_USUB8_IMM || defined DP_SEL_IMM || defined DP_SXTB_IMM || defined DP_SXTH_IMM || \
    defined DP_UXTB_IMM || defined DP_UXTH_IMM || defined DP_SDIV_PC || defined DP_SDIV_SP || \
    defined DP_UDIV_SP || defined DP_CLZ_SP || defined DP_CLZ_PC || defined DP_REV_PC || \
    defined DP_SXTB_PC || defined DP_MUL_SP || defined DP_MUL_IMM || defined DP_SDIV_VREG || \
    defined DP_MUL_SHIFT || defined DP_SDIV_SHIFT || defined DP_SUB_VREG || defined DP_ADD_IMM_RN || \
    defined DP_SUB_IMM_RN || defined DP_BFC_REG_WIDTH || defined DP_BFC_REG_LSB || \
    defined DP_BFC_WRAP || defined DP_BFC_WIDTH0
int dp_error_sentinel(void)
{
  int after = ; /* the second, independent error: a compiler that crashes or
                   stops at the first one never prints this line */
  return after;
}
#endif

int main(void) { return 0; }
