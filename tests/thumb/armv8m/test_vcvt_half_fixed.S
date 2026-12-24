.syntax unified
.thumb

.global _start
_start:

.global test_vcvt_half_fixed
test_vcvt_half_fixed:
    vcvtb.f32.f16 s0, s0
    vcvtb.f32.f16 s5, s9
    vcvtb.f32.f16 s16, s16
    vcvtb.f32.f16 s31, s31
    vcvtb.f32.f16 s17, s30
    vcvtt.f16.f32 s0, s0
    vcvtt.f16.f32 s16, s16
    vcvtt.f16.f32 s31, s31
    vcvtt.f16.f32 s23, s12
    vcvt.f32.s32 s0, s0, #1
    vcvt.f32.s32 s0, s0, #2
    vcvt.f32.s32 s0, s0, #16
    vcvt.f32.s32 s0, s0, #31
    vcvt.f32.s32 s0, s0, #32
    vcvt.f32.u32 s3, s3, #3
    vcvt.s32.f32 s16, s16, #2
    vcvt.u32.f32 s31, s31, #31
    bx lr
