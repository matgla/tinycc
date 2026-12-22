// float-abi: hard
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline)) static uint32_t dp_conv(float x) {
  uint32_t hi = 0;
  __asm__ volatile(".fpu fpv5-d16\n\t"
                   "vmov s0, %1\n\t"
                   "vcvt.f64.f32 d2, s0\n\t"
                   "vmov %0, s5"
                   : "=r"(hi)
                   : "r"(x)
                   : "s0", "d2");
  return hi;
}

__attribute__((noinline)) static uint32_t dp_to_sp(double d) {
  uint32_t r = 0;
  uint32_t bits[2];
  __builtin_memcpy(bits, &d, 8);
  __asm__ volatile(".fpu fpv5-d16\n\t"
                   "vmov d2, %1, %2\n\t"
                   "vcvt.f32.f64 s0, d2\n\t"
                   "vmov %0, s0"
                   : "=r"(r)
                   : "r"(bits[0]), "r"(bits[1])
                   : "d2", "s0");
  return r;
}

int main(void) {
  printf("0x%08x 0x%08x\n", dp_conv(1.0f), dp_to_sp(2.5));
  return 0;
}