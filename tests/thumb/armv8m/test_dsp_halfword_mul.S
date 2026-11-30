.syntax unified
.thumb

.global _start
_start:

.global test_dsp_halfword_mul
test_dsp_halfword_mul:
    smulbb r0, r1, r2
    smulbb r8, r9, r10
    smulbb r3, r12, lr
    smlabb r0, r1, r2, r3
    smlabb r8, r9, r10, r11
    smlabb r4, r12, lr, r5
    smlalbb r0, r1, r2, r3
    smlalbb r8, r9, r10, r11
    smlalbb r12, lr, r4, r5
    ite eq
    smulbbeq r0, r1, r2
    smlabbne r4, r5, r6, r7
    smulbt r0, r1, r2
    smulbt r8, r9, r10
    smulbt r3, r12, lr
    smlabt r0, r1, r2, r3
    smlabt r8, r9, r10, r11
    smlabt r4, r12, lr, r5
    smlalbt r0, r1, r2, r3
    smlalbt r8, r9, r10, r11
    smlalbt r12, lr, r4, r5
    ite eq
    smulbteq r0, r1, r2
    smlabtne r4, r5, r6, r7
    smultb r0, r1, r2
    smultb r8, r9, r10
    smultb r3, r12, lr
    smlatb r0, r1, r2, r3
    smlatb r8, r9, r10, r11
    smlatb r4, r12, lr, r5
    smlaltb r0, r1, r2, r3
    smlaltb r8, r9, r10, r11
    smlaltb r12, lr, r4, r5
    ite eq
    smultbeq r0, r1, r2
    smlatbne r4, r5, r6, r7
    smultt r0, r1, r2
    smultt r8, r9, r10
    smultt r3, r12, lr
    smlatt r0, r1, r2, r3
    smlatt r8, r9, r10, r11
    smlatt r4, r12, lr, r5
    smlaltt r0, r1, r2, r3
    smlaltt r8, r9, r10, r11
    smlaltt r12, lr, r4, r5
    ite eq
    smultteq r0, r1, r2
    smlattne r4, r5, r6, r7
    smulwb r0, r1, r2
    smulwb r8, r9, r10
    smlawb r0, r1, r2, r3
    smlawb r8, r9, r10, r11
    ite eq
    smulwbeq r0, r1, r2
    smlawbne r4, r5, r6, r7
    smulwt r0, r1, r2
    smulwt r8, r9, r10
    smlawt r0, r1, r2, r3
    smlawt r8, r9, r10, r11
    ite eq
    smulwteq r0, r1, r2
    smlawtne r4, r5, r6, r7
