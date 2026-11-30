.syntax unified
.thumb

.global _start
_start:

.global test_dsp_qarith
test_dsp_qarith:
    qadd r0, r1, r2
    qadd r8, r9, r10
    qadd r12, lr, r3
    qadd r4, r4, r5
    qsub r0, r1, r2
    qsub r8, r9, r10
    qsub r12, lr, r3
    qsub r4, r4, r5
    qdadd r0, r1, r2
    qdadd r8, r9, r10
    qdadd r12, lr, r3
    qdadd r4, r4, r5
    qdsub r0, r1, r2
    qdsub r8, r9, r10
    qdsub r12, lr, r3
    qdsub r4, r4, r5
    ite eq
    qaddeq r0, r1, r2
    qdsubne r4, r5, r6
