.syntax unified
.thumb

.global _start
_start:

.global test_dsp_mmul
test_dsp_mmul:
    smmul r0, r1, r2
    smmul r8, r9, r10
    smmul r12, lr, r3
    smmulr r0, r1, r2
    smmulr r8, r9, r10
    smmulr r12, lr, r3
    smmla r0, r1, r2, r3
    smmla r8, r9, r10, r11
    smmla r12, lr, r3, r4
    smmlar r0, r1, r2, r3
    smmlar r8, r9, r10, r11
    smmlar r12, lr, r3, r4
    smmls r0, r1, r2, r3
    smmls r8, r9, r10, r11
    smmls r12, lr, r3, r4
    smmlsr r0, r1, r2, r3
    smmlsr r8, r9, r10, r11
    smmlsr r12, lr, r3, r4
    usada8 r0, r1, r2, r3
    usada8 r8, r9, r10, r11
    usada8 r12, lr, r3, r4
    usad8 r0, r1, r2
    usad8 r8, r9, r10
    usad8 r12, lr, r3
    ite eq
    smmuleq r0, r1, r2
    smmlsrne r4, r5, r6, r7
    ite eq
    usad8eq r0, r1, r2
    usada8ne r4, r5, r6, r7
