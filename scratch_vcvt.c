// scratch: does QEMU mps2-an505 execute vcvt.f64.f32?
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline)) static uint32_t dp_conv(float x) {
  uint32_t hi = 0;
  __asm__ volatile("vmov s0, %1\n\t"
                   "vcvt.f64.f32 d2, s0\n\t"
                   "vmov %0, s5"
                   : "=r"(hi)
                   : "r"(x)
                   : "s0", "d2");
  return hi;
}

int main(void) {
  printf("0x%08x\n", dp_conv(1.0f));
  return 0;
}