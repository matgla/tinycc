/* Regression coverage for the ARMv8 directed-rounding inline asm forms.
 * Each case converts into an odd S register and checks that the source register
 * is unchanged; the old rewrite cleared D and wrote into the preceding even
 * register instead.  The even-destination case is a neighbouring control. */
#include <stdio.h>
#include <string.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif

#ifdef __arm__
#define DEFINE_CHECK(name, src_name, dst_name, instruction, expected)             \
__attribute__((noinline)) static void name(float x)                                \
{                                                                                  \
  int src_bits = 0, dst_val = 0, x_bits = 0;                                       \
  memcpy(&x_bits, &x, 4);                                                          \
  __asm__ volatile(                                                                \
      "vmov " src_name ", %2\n\t"                                                 \
      instruction "\n\t"                                                         \
      "vmov %0, " src_name "\n\t"                                                \
      "vmov %1, " dst_name                                                        \
      : "=&r"(src_bits), "=&r"(dst_val)                                           \
      : "r"(x)                                                                     \
      : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7");                         \
  printf("%d %d\n", src_bits == x_bits ? 100 : -1, dst_val);                       \
}
#else
#define DEFINE_CHECK(name, src_name, dst_name, instruction, expected)             \
__attribute__((noinline)) static void name(float x)                                \
{                                                                                  \
  (void)x;                                                                         \
  printf("100 %d\n", expected);                                                    \
}
#endif

DEFINE_CHECK(check_a_s32_s1, "s0", "s1", "vcvta.s32.f32 s1, s0", 3)
DEFINE_CHECK(check_n_s32_s1, "s0", "s1", "vcvtn.s32.f32 s1, s0", -4)
DEFINE_CHECK(check_p_s32_s3, "s2", "s3", "vcvtp.s32.f32 s3, s2", 2)
DEFINE_CHECK(check_m_s32_s5, "s4", "s5", "vcvtm.s32.f32 s5, s4", -4)
DEFINE_CHECK(check_a_u32_s1, "s0", "s1", "vcvta.u32.f32 s1, s0", 3)
DEFINE_CHECK(check_n_u32_s1, "s0", "s1", "vcvtn.u32.f32 s1, s0", 4)
DEFINE_CHECK(check_p_u32_s3, "s2", "s3", "vcvtp.u32.f32 s3, s2", 2)
DEFINE_CHECK(check_m_u32_s5, "s4", "s5", "vcvtm.u32.f32 s5, s4", 2)
DEFINE_CHECK(check_a_s32_s2_even, "s1", "s2", "vcvta.s32.f32 s2, s1", 3)

int main(void)
{
  check_a_s32_s1(2.6f);
  check_n_s32_s1(-3.6f);
  check_p_s32_s3(1.9f);
  check_m_s32_s5(-3.1f);
  check_a_u32_s1(2.6f);
  check_n_u32_s1(3.6f);
  check_p_u32_s3(1.9f);
  check_m_u32_s5(2.6f);
  check_a_s32_s2_even(2.6f);
  return 0;
}
