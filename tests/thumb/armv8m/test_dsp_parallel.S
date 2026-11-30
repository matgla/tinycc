.syntax unified
.thumb

.global _start
_start:

.global test_dsp_parallel
test_dsp_parallel:
    sadd8 r0, r1, r2
    sadd8 r3, r4, r5
    sadd8 r8, r9, r10
    ite eq
    sadd8eq r0, r1, r2
    sadd8ne r9, r10, r11
    sadd16 r0, r1, r2
    sadd16 r3, r4, r5
    sadd16 r8, r9, r10
    ite eq
    sadd16eq r0, r1, r2
    sadd16ne r9, r10, r11
    sasx r0, r1, r2
    sasx r3, r4, r5
    sasx r8, r9, r10
    ite eq
    sasxeq r0, r1, r2
    sasxne r9, r10, r11
    ssub8 r0, r1, r2
    ssub8 r3, r4, r5
    ssub8 r8, r9, r10
    ite eq
    ssub8eq r0, r1, r2
    ssub8ne r9, r10, r11
    ssub16 r0, r1, r2
    ssub16 r3, r4, r5
    ssub16 r8, r9, r10
    ite eq
    ssub16eq r0, r1, r2
    ssub16ne r9, r10, r11
    ssax r0, r1, r2
    ssax r3, r4, r5
    ssax r8, r9, r10
    ite eq
    ssaxeq r0, r1, r2
    ssaxne r9, r10, r11
    qadd8 r0, r1, r2
    qadd8 r3, r4, r5
    qadd8 r8, r9, r10
    ite eq
    qadd8eq r0, r1, r2
    qadd8ne r9, r10, r11
    qadd16 r0, r1, r2
    qadd16 r3, r4, r5
    qadd16 r8, r9, r10
    ite eq
    qadd16eq r0, r1, r2
    qadd16ne r9, r10, r11
    qasx r0, r1, r2
    qasx r3, r4, r5
    qasx r8, r9, r10
    ite eq
    qasxeq r0, r1, r2
    qasxne r9, r10, r11
    qsub8 r0, r1, r2
    qsub8 r3, r4, r5
    qsub8 r8, r9, r10
    ite eq
    qsub8eq r0, r1, r2
    qsub8ne r9, r10, r11
    qsub16 r0, r1, r2
    qsub16 r3, r4, r5
    qsub16 r8, r9, r10
    ite eq
    qsub16eq r0, r1, r2
    qsub16ne r9, r10, r11
    qsax r0, r1, r2
    qsax r3, r4, r5
    qsax r8, r9, r10
    ite eq
    qsaxeq r0, r1, r2
    qsaxne r9, r10, r11
    shadd8 r0, r1, r2
    shadd8 r3, r4, r5
    shadd8 r8, r9, r10
    ite eq
    shadd8eq r0, r1, r2
    shadd8ne r9, r10, r11
    shadd16 r0, r1, r2
    shadd16 r3, r4, r5
    shadd16 r8, r9, r10
    ite eq
    shadd16eq r0, r1, r2
    shadd16ne r9, r10, r11
    shasx r0, r1, r2
    shasx r3, r4, r5
    shasx r8, r9, r10
    ite eq
    shasxeq r0, r1, r2
    shasxne r9, r10, r11
    shsub8 r0, r1, r2
    shsub8 r3, r4, r5
    shsub8 r8, r9, r10
    ite eq
    shsub8eq r0, r1, r2
    shsub8ne r9, r10, r11
    shsub16 r0, r1, r2
    shsub16 r3, r4, r5
    shsub16 r8, r9, r10
    ite eq
    shsub16eq r0, r1, r2
    shsub16ne r9, r10, r11
    shsax r0, r1, r2
    shsax r3, r4, r5
    shsax r8, r9, r10
    ite eq
    shsaxeq r0, r1, r2
    shsaxne r9, r10, r11
    uadd8 r0, r1, r2
    uadd8 r3, r4, r5
    uadd8 r8, r9, r10
    ite eq
    uadd8eq r0, r1, r2
    uadd8ne r9, r10, r11
    uadd16 r0, r1, r2
    uadd16 r3, r4, r5
    uadd16 r8, r9, r10
    ite eq
    uadd16eq r0, r1, r2
    uadd16ne r9, r10, r11
    uasx r0, r1, r2
    uasx r3, r4, r5
    uasx r8, r9, r10
    ite eq
    uasxeq r0, r1, r2
    uasxne r9, r10, r11
    usub8 r0, r1, r2
    usub8 r3, r4, r5
    usub8 r8, r9, r10
    ite eq
    usub8eq r0, r1, r2
    usub8ne r9, r10, r11
    usub16 r0, r1, r2
    usub16 r3, r4, r5
    usub16 r8, r9, r10
    ite eq
    usub16eq r0, r1, r2
    usub16ne r9, r10, r11
    usax r0, r1, r2
    usax r3, r4, r5
    usax r8, r9, r10
    ite eq
    usaxeq r0, r1, r2
    usaxne r9, r10, r11
    uqadd8 r0, r1, r2
    uqadd8 r3, r4, r5
    uqadd8 r8, r9, r10
    ite eq
    uqadd8eq r0, r1, r2
    uqadd8ne r9, r10, r11
    uqadd16 r0, r1, r2
    uqadd16 r3, r4, r5
    uqadd16 r8, r9, r10
    ite eq
    uqadd16eq r0, r1, r2
    uqadd16ne r9, r10, r11
    uqasx r0, r1, r2
    uqasx r3, r4, r5
    uqasx r8, r9, r10
    ite eq
    uqasxeq r0, r1, r2
    uqasxne r9, r10, r11
    uqsub8 r0, r1, r2
    uqsub8 r3, r4, r5
    uqsub8 r8, r9, r10
    ite eq
    uqsub8eq r0, r1, r2
    uqsub8ne r9, r10, r11
    uqsub16 r0, r1, r2
    uqsub16 r3, r4, r5
    uqsub16 r8, r9, r10
    ite eq
    uqsub16eq r0, r1, r2
    uqsub16ne r9, r10, r11
    uqsax r0, r1, r2
    uqsax r3, r4, r5
    uqsax r8, r9, r10
    ite eq
    uqsaxeq r0, r1, r2
    uqsaxne r9, r10, r11
    uhadd8 r0, r1, r2
    uhadd8 r3, r4, r5
    uhadd8 r8, r9, r10
    ite eq
    uhadd8eq r0, r1, r2
    uhadd8ne r9, r10, r11
    uhadd16 r0, r1, r2
    uhadd16 r3, r4, r5
    uhadd16 r8, r9, r10
    ite eq
    uhadd16eq r0, r1, r2
    uhadd16ne r9, r10, r11
    uhasx r0, r1, r2
    uhasx r3, r4, r5
    uhasx r8, r9, r10
    ite eq
    uhasxeq r0, r1, r2
    uhasxne r9, r10, r11
    uhsub8 r0, r1, r2
    uhsub8 r3, r4, r5
    uhsub8 r8, r9, r10
    ite eq
    uhsub8eq r0, r1, r2
    uhsub8ne r9, r10, r11
    uhsub16 r0, r1, r2
    uhsub16 r3, r4, r5
    uhsub16 r8, r9, r10
    ite eq
    uhsub16eq r0, r1, r2
    uhsub16ne r9, r10, r11
    uhsax r0, r1, r2
    uhsax r3, r4, r5
    uhsax r8, r9, r10
    ite eq
    uhsaxeq r0, r1, r2
    uhsaxne r9, r10, r11
