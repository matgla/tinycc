.syntax unified
.thumb

.global _start
_start:

.global test_dsp_sat16_extend
test_dsp_sat16_extend:
    ssat16 r0, #1, r1
    ssat16 r2, #8, r3
    ssat16 r10, #16, r11
    usat16 r0, #0, r1
    usat16 r2, #7, r3
    usat16 r10, #15, r11
    ite eq
    ssat16eq r0, #4, r1
    usat16ne r2, #9, r3
    sxtb16 r0, r1
    sxtb16 r8, r9
    sxtb16 r2, r3, ror #8
    sxtb16 r4, r5, ror #16
    sxtb16 r10, r11, ror #24
    sxtb16 r12, lr, ror #0
    uxtb16 r0, r1
    uxtb16 r8, r9
    uxtb16 r2, r3, ror #8
    uxtb16 r4, r5, ror #16
    uxtb16 r10, r11, ror #24
    uxtb16 r12, lr, ror #0
    sxtab16 r0, r1, r2
    sxtab16 r8, r9, r10
    sxtab16 r2, r3, r4, ror #8
    sxtab16 r4, r5, r6, ror #16
    sxtab16 r10, r11, r12, ror #24
    uxtab16 r0, r1, r2
    uxtab16 r8, r9, r10
    uxtab16 r2, r3, r4, ror #8
    uxtab16 r4, r5, r6, ror #16
    uxtab16 r10, r11, r12, ror #24
    ite eq
    sxtb16eq r0, r1, ror #8
    uxtab16ne r2, r3, r4, ror #16
