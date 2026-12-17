.syntax unified
.thumb

.global _start
_start:

.global test_ubfx_uxtab
test_ubfx_uxtab:
    ubfx r0, r1, #0, #8
    ubfx r2, r3, #4, #12
    ubfx r10, r11, #16, #16
    sbfx r0, r1, #0, #8
    sbfx r4, r5, #3, #13
    sbfx r9, r12, #20, #8
    uxtab r0, r1, r2
    uxtab r8, r9, r10
    uxtab r2, r3, r4, ror #8
    uxtab r4, r5, r6, ror #16
    uxtab r10, r11, r12, ror #24
    sxtab r0, r1, r2
    sxtab r8, r9, r10
    sxtab r2, r3, r4, ror #8
    uxtah r0, r1, r2
    sxtah r3, r4, r5, ror #16
    bx lr
