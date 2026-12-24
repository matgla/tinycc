/* docs/bugs/asm-vcvt-directed-rounding-drops-d-bit.md: the ARMv8
 * directed-rounding rewrite of vcvt{a,n,p,m}.{s32,u32}.{f32,f64} rebuilt the
 * opcode with (result.opcode & ~0xffff0000u & ~(1u << 7)) | 0xfebc0000u | ...,
 * which cleared bit 22 -- the D bit, the LSB of the destination S register --
 * so every odd destination (s1, s3, s5, ...) silently wrote its result into
 * the preceding even register instead.  The first four cases are the report's
 * reproducers (vcvta/vcvtn -> s1, vcvtp -> s3, vcvtm -> s5): each loads the
 * value into s0, converts to the odd destination, and checks that the source
 * register kept its bits and the destination received the converted value.
 * The neighbours keep the fix from being too broad: a u32 destination (the
 * op bit must stay clear there, the D bit still needed), an even destination
 * (D = 0, the path the bug left alone), and the 'r' form, which keeps the
 * FPSCR rounding mode and must not gain or lose a bit.
 *
 * The rounding modes, probed on the QEMU MPS2-AN505 (fpv5-sp-d16): vcvta
 * rounds to nearest with ties away from zero (2.5 -> 3, -2.5 -> -3), vcvtn
 * to nearest with ties to even (2.5 -> 2, -2.5 -> -2), vcvtp toward
 * +infinity (ceil), vcvtm toward -infinity (floor); vcvtr uses the FPSCR
 * default, round-to-nearest-even.  The host fallback below computes the same
 * values with plain arithmetic: register_test.py builds the .expect with a
 * bare "gcc -O2" and no -lm. */
#include <stdio.h>
#include <string.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif

#ifndef __arm__
static int rnd_half_away(float v) /* vcvta: nearest, ties away from zero */
{
  float a = v < 0 ? -v : v;
  int t = (int)a;
  if (a - (float)t >= 0.5f)
    t++;
  return v < 0 ? -t : t;
}

static int rnd_half_even(float v) /* vcvtn / vcvtr: nearest, ties to even */
{
  float a = v < 0 ? -v : v;
  int t = (int)a;
  float f = a - (float)t;
  if (f > 0.5f || (f == 0.5f && (t & 1)))
    t++;
  return v < 0 ? -t : t;
}

static int rnd_up(float v) /* vcvtp: toward +infinity */
{
  int t = (int)v;
  return (float)t == v ? t : (v > 0 ? t + 1 : t);
}

static int rnd_down(float v) /* vcvtm: toward -infinity */
{
  int t = (int)v;
  return (float)t == v ? t : (v < 0 ? t - 1 : t);
}
#endif

/* Report reproducer 1: vcvta.s32.f32 s1, s0.  2.6f rounds to 3 (nearest). */
__attribute__((noinline)) static void check_vcvta_s1(float x)
{
  int s0_bits = 0, s1_val = 0, x_bits = 0;
#ifdef __arm__
  memcpy(&x_bits, &x, 4);
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s1, %3\n\t"
      "vcvta.s32.f32 s1, s0\n\t"
      "vmov %0, s0\n\t"
      "vmov %1, s1"
      : "=&r"(s0_bits), "=&r"(s1_val)
      : "r"(x), "r"(100)
      : "s0", "s1");
  printf("%d %d\n", s0_bits == x_bits ? 100 : -1, s1_val);
#else
  printf("100 %d\n", rnd_half_away(x));
#endif
}

/* Report reproducer 2: vcvtn.s32.f32 s1, s0.  -3.6f rounds to -4 (nearest). */
__attribute__((noinline)) static void check_vcvtn_s1(float x)
{
  int s0_bits = 0, s1_val = 0, x_bits = 0;
#ifdef __arm__
  memcpy(&x_bits, &x, 4);
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s1, %3\n\t"
      "vcvtn.s32.f32 s1, s0\n\t"
      "vmov %0, s0\n\t"
      "vmov %1, s1"
      : "=&r"(s0_bits), "=&r"(s1_val)
      : "r"(x), "r"(100)
      : "s0", "s1");
  printf("%d %d\n", s0_bits == x_bits ? 100 : -1, s1_val);
#else
  printf("100 %d\n", rnd_half_even(x));
#endif
}

/* Report reproducer 3: vcvtp.s32.f32 s3, s0.  1.9f rounds to 2 (ceil); s2
 * must keep the 200 loaded into it. */
__attribute__((noinline)) static void check_vcvtp_s3(float x)
{
  int s2_val = 0, s3_val = 0;
#ifdef __arm__
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s2, %3\n\t"
      "vcvtp.s32.f32 s3, s0\n\t"
      "vmov %0, s2\n\t"
      "vmov %1, s3"
      : "=&r"(s2_val), "=&r"(s3_val)
      : "r"(x), "r"(200)
      : "s0", "s2", "s3");
  printf("%d %d\n", s2_val, s3_val);
#else
  printf("200 %d\n", rnd_up(x));
#endif
}

/* Report reproducer 4: vcvtm.s32.f32 s5, s0.  -3.1f rounds to -4 (floor);
 * s4 must keep the 300 loaded into it. */
__attribute__((noinline)) static void check_vcvtm_s5(float x)
{
  int s4_val = 0, s5_val = 0;
#ifdef __arm__
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s4, %3\n\t"
      "vcvtm.s32.f32 s5, s0\n\t"
      "vmov %0, s4\n\t"
      "vmov %1, s5"
      : "=&r"(s4_val), "=&r"(s5_val)
      : "r"(x), "r"(300)
      : "s0", "s4", "s5");
  printf("%d %d\n", s4_val, s5_val);
#else
  printf("300 %d\n", rnd_down(x));
#endif
}

/* Neighbour: an unsigned destination.  vcvtm.u32.f32 s5, s0 with 2.6f gives
 * 2 (floor); the op bit (bit 7) must stay clear for u32, and the D bit is
 * still needed for the odd destination. */
__attribute__((noinline)) static void check_vcvtm_u32_s5(float x)
{
  int s4_val = 0, s5_val = 0;
#ifdef __arm__
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s4, %3\n\t"
      "vcvtm.u32.f32 s5, s0\n\t"
      "vmov %0, s4\n\t"
      "vmov %1, s5"
      : "=&r"(s4_val), "=&r"(s5_val)
      : "r"(x), "r"(300)
      : "s0", "s4", "s5");
  printf("%d %d\n", s4_val, s5_val);
#else
  printf("300 %d\n", rnd_down(x));
#endif
}

/* Neighbour: an even destination (D = 0).  vcvta.s32.f32 s2, s1 must keep
 * working: the source s1 untouched, the result in s2. */
__attribute__((noinline)) static void check_vcvta_s2_even(float x)
{
  int s1_bits = 0, s2_val = 0, x_bits = 0;
#ifdef __arm__
  memcpy(&x_bits, &x, 4);
  __asm__ volatile(
      "vmov s1, %2\n\t"
      "vmov s2, %3\n\t"
      "vcvta.s32.f32 s2, s1\n\t"
      "vmov %0, s1\n\t"
      "vmov %1, s2"
      : "=&r"(s1_bits), "=&r"(s2_val)
      : "r"(x), "r"(100)
      : "s1", "s2");
  printf("%d %d\n", s1_bits == x_bits ? 100 : -1, s2_val);
#else
  printf("100 %d\n", rnd_half_away(x));
#endif
}

/* Neighbour: the 'r' form, which only clears the op bit and keeps the FPSCR
 * rounding mode (reset state: round-to-nearest-even, so 2.5 -> 2).  Its odd
 * destination s1 must keep receiving the result too. */
__attribute__((noinline)) static void check_vcvtr_s1(float x)
{
  int s0_bits = 0, s1_val = 0, x_bits = 0;
#ifdef __arm__
  memcpy(&x_bits, &x, 4);
  __asm__ volatile(
      "vmov s0, %2\n\t"
      "vmov s1, %3\n\t"
      "vcvtr.s32.f32 s1, s0\n\t"
      "vmov %0, s0\n\t"
      "vmov %1, s1"
      : "=&r"(s0_bits), "=&r"(s1_val)
      : "r"(x), "r"(100)
      : "s0", "s1");
  printf("%d %d\n", s0_bits == x_bits ? 100 : -1, s1_val);
#else
  printf("100 %d\n", rnd_half_even(x));
#endif
}

int main(void)
{
  check_vcvta_s1(2.6f);
  check_vcvtn_s1(-3.6f);
  check_vcvtp_s3(1.9f);
  check_vcvtm_s5(-3.1f);
  check_vcvtm_u32_s5(2.6f);
  check_vcvta_s2_even(2.6f);
  check_vcvtr_s1(2.5f);
  return 0;
}