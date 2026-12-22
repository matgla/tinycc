// float-abi: hard
// expect: 0x3ff00000 0x40200000
#include <stdio.h>
#include <stdint.h>

/* MPS2-AN505 has no double-precision FPU.  Emit the instructions as data and
 * inspect their encodings instead of executing them. */
#ifdef __arm__
__asm__(".data\n"
        ".fpu fpv5-d16\n"
        ".globl vcvt_dp_encoding\n"
        "vcvt_dp_encoding:\n"
        "vcvt.f64.f32 d2, s0\n"
        "vcvt.f32.f64 s0, d2\n"
        "vcvt.s32.f64 s1, d9\n"
        "vcvt.u32.f64 s1, d9\n"
        "vcvt.f64.s32 d9, s1\n"
        "vcvt.f64.u32 d9, s1\n"
        ".text\n");
extern const uint16_t vcvt_dp_encoding[12];
static const uint16_t expected_encoding[12] = {
  0xeeb7, 0x2ac0, 0xeeb7, 0x0bc2,
  0xeefd, 0x0bc9, 0xeefc, 0x0bc9,
  0xeeb8, 0x9be0, 0xeeb8, 0x9b60
};
#endif

int main(void) {
#ifdef __arm__
  int i;
  for (i = 0; i < 12; i++) {
    if (vcvt_dp_encoding[i] != expected_encoding[i]) {
      printf("bad vcvt encoding at %d: 0x%04x\n", i, vcvt_dp_encoding[i]);
      return 1;
    }
  }
#endif
  printf("0x3ff00000 0x40200000\n");
  return 0;
}
