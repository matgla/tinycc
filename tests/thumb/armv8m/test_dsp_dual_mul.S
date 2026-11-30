.syntax unified
.thumb

.global _start
_start:

.global test_dsp_dual_mul
test_dsp_dual_mul:
    smuad r0, r1, r2
    smuad r8, r9, r10
    smuad r12, lr, r3
    smuadx r0, r1, r2
    smuadx r8, r9, r10
    smuadx r12, lr, r3
    smusd r0, r1, r2
    smusd r8, r9, r10
    smusd r12, lr, r3
    smusdx r0, r1, r2
    smusdx r8, r9, r10
    smusdx r12, lr, r3
    smlad r0, r1, r2, r3
    smlad r8, r9, r10, r11
    smlad r12, lr, r3, r4
    smladx r0, r1, r2, r3
    smladx r8, r9, r10, r11
    smladx r12, lr, r3, r4
    smlsd r0, r1, r2, r3
    smlsd r8, r9, r10, r11
    smlsd r12, lr, r3, r4
    smlsdx r0, r1, r2, r3
    smlsdx r8, r9, r10, r11
    smlsdx r12, lr, r3, r4
    smlald r0, r1, r2, r3
    smlald r8, r9, r10, r11
    smlald r12, lr, r3, r4
    smlaldx r0, r1, r2, r3
    smlaldx r8, r9, r10, r11
    smlaldx r12, lr, r3, r4
    smlsld r0, r1, r2, r3
    smlsld r8, r9, r10, r11
    smlsld r12, lr, r3, r4
    smlsldx r0, r1, r2, r3
    smlsldx r8, r9, r10, r11
    smlsldx r12, lr, r3, r4
    ite eq
    smladeq r0, r1, r2, r3
    smlaldxne r4, r5, r6, r7
    ite ne
    smuadxne r0, r1, r2
    smlsldeq r4, r5, r6, r7
