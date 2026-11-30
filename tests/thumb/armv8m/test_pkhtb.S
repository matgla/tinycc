.syntax unified
.thumb

.global _start
_start:

.global test_pkhtb
test_pkhtb:
    pkhtb r0, r1, r2
    pkhtb r8, r9, r10
    pkhtb r0, r1, r2, asr #1
    pkhtb r3, r4, r5, asr #31
    pkhtb r6, r7, r8, asr #32

    ite eq
    pkhtbeq r0, r1, r2
    pkhtbne r3, r4, r5, asr #32
