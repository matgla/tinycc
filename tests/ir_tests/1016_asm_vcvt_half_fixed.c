/* docs/bugs/asm-vcvt-half-fixed-forms-rejected.md: the inline assembler refused
 * "vcvtb.f32.f16" ("vcvt: unsupported conversion from f16 to f32") and the
 * fixed-point "vcvt.f32.s32 s0, s0, #2" ("end of line expected").  The report's
 * two reproducers are f_half(0x4100) -- the binary16 image 0x4100 is 2.5, so the
 * conversion gives 0x40200000 -- and f_fixed2(10) -- a binary point 2 from the
 * right turns the integer 10 into 10 * 2^-2 = 2.5.  The rest keeps the fix from
 * being too narrow: a destination other than the source (Vd and Vm are separate
 * fields), the two high S registers the encoding packs as D and M bits, the
 * IT-block form, the three other fixed-point directions, and the ends of the
 * 1..32 binary point (its five bits sit split, imm4 in bits 3-0 and M in bit 5).
 *
 * The F32 -> F16 direction is locked by tests/thumb/armv8m/test_vcvt_half_fixed.S,
 * which compares the encodings with the ones GNU as produces: this program can
 * only observe a half value through the conversions that read one back. */
#include <stdio.h>
#include <string.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif

/* The single-precision value exactly equal to a binary16 image, which lives in
 * the low half of an S register.  Only finite normals are used here. */
static unsigned half_to_single(unsigned h)
{
  return (((h >> 15) & 1u) << 31) | ((((h >> 10) & 0x1fu) - 15u + 127u) << 23) | ((h & 0x3ffu) << 13);
}

/* VCVT.F32.{S32,U32} Sd, Sd, #shift: the register holds an integer and the
 * result is that integer scaled by 2^-shift. */
static unsigned int_to_float_fixed(unsigned v, unsigned shift, int signed_)
{
  float r = signed_ ? (float)(int)v / (float)(1ull << shift) : (float)v / (float)(1ull << shift);
  unsigned out;
  memcpy(&out, &r, sizeof out);
  return out;
}

/* VCVT.{S32,U32}.F32 Sd, Sd, #shift: the single-precision value scaled by
 * 2^shift, rounded to nearest (the FPSCR default) and kept in the register as
 * an integer.  Every value below is an exact multiple, so no rounding happens. */
static unsigned float_to_int_fixed(unsigned bits, unsigned shift, int signed_)
{
  float v;
  memcpy(&v, &bits, sizeof v);
  double scaled = (double)v * (double)(1ull << shift);
  return signed_ ? (unsigned)(int)scaled : (unsigned)(unsigned long long)scaled;
}

/* Report's reproducer: VCVTB.F32.F16, rounding to nearest with the FPSCR mode. */
__attribute__((noinline)) static unsigned f_half(unsigned half)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvtb.f32.f16 s0, s0\n\tvmov %0, s0" : "=r"(r) : "r"(half) : "s0");
#else
  r = half_to_single(half);
#endif
  return r;
}

/* A destination register other than the source. */
__attribute__((noinline)) static unsigned f_half_other(unsigned half)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvtb.f32.f16 s1, s0\n\tvmov %0, s1" : "=r"(r) : "r"(half) : "s0", "s1");
#else
  r = half_to_single(half);
#endif
  return r;
}

/* s17 <- s30: both registers above s15, so the encoding's D and M bits are set
 * while Vd and Vm keep the low four. */
__attribute__((noinline)) static unsigned f_half_high(unsigned half)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s30, %1\n\tvcvtb.f32.f16 s17, s30\n\tvmov %0, s17" : "=r"(r) : "r"(half) : "s17", "s30");
#else
  r = half_to_single(half);
#endif
  return r;
}

/* A T32 VFP instruction carries no condition field: inside an IT block the
 * condition comes from the IT (docs/bugs/asm-conditional-vcvt-rejected.md), and
 * the mode letter 'b' does not stop a condition from being written.  With c == 0
 * the conversion does not run and s0 still holds the binary16 image. */
__attribute__((noinline)) static unsigned f_half_cond(unsigned half, int c)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tcmp %[c], #0\n\tit ne\n\tvcvtbne.f32.f16 s0, s0\n\tvmov %0, s0"
                   : "=r"(r)
                   : "r"(half), [c] "r"(c)
                   : "s0", "cc");
#else
  r = c ? half_to_single(half) : half;
#endif
  return r;
}

/* Report's reproducer: the fixed-point form, binary point 2 from the right. */
__attribute__((noinline)) static unsigned f_fixed2(int v)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.f32.s32 s0, s0, #2\n\tvmov %0, s0" : "=r"(r) : "r"(v) : "s0");
#else
  r = int_to_float_fixed((unsigned)v, 2, 1);
#endif
  return r;
}

/* The two ends of the binary point.  #1 and #2 both put 1111 in bits 3-0 and
 * differ only in M; #31 and #32 both put 0 there and differ only in M. */
__attribute__((noinline)) static unsigned f_fixed1(int v)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.f32.s32 s0, s0, #1\n\tvmov %0, s0" : "=r"(r) : "r"(v) : "s0");
#else
  r = int_to_float_fixed((unsigned)v, 1, 1);
#endif
  return r;
}

__attribute__((noinline)) static unsigned f_fixed31(int v)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.f32.s32 s0, s0, #31\n\tvmov %0, s0" : "=r"(r) : "r"(v) : "s0");
#else
  r = int_to_float_fixed((unsigned)v, 31, 1);
#endif
  return r;
}

__attribute__((noinline)) static unsigned f_fixed32(int v)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.f32.s32 s0, s0, #32\n\tvmov %0, s0" : "=r"(r) : "r"(v) : "s0");
#else
  r = int_to_float_fixed((unsigned)v, 32, 1);
#endif
  return r;
}

/* The unsigned source form. */
__attribute__((noinline)) static unsigned f_fixed_u32(unsigned v)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.f32.u32 s0, s0, #3\n\tvmov %0, s0" : "=r"(r) : "r"(v) : "s0");
#else
  r = int_to_float_fixed(v, 3, 0);
#endif
  return r;
}

/* The other direction: a single-precision value to a fixed-point integer. */
__attribute__((noinline)) static unsigned f_to_fixed2(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.s32.f32 s0, s0, #2\n\tvmov %0, s0" : "=r"(r) : "r"(bits) : "s0");
#else
  r = float_to_int_fixed(bits, 2, 1);
#endif
  return r;
}

__attribute__((noinline)) static unsigned f_to_fixed2_high(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s16, %1\n\tvcvt.s32.f32 s16, s16, #2\n\tvmov %0, s16" : "=r"(r) : "r"(bits) : "s16");
#else
  r = float_to_int_fixed(bits, 2, 1);
#endif
  return r;
}

__attribute__((noinline)) static unsigned f_to_fixed_u32(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.u32.f32 s0, s0, #3\n\tvmov %0, s0" : "=r"(r) : "r"(bits) : "s0");
#else
  r = float_to_int_fixed(bits, 3, 0);
#endif
  return r;
}

/* The plain, unshifted conversions the report does not touch must keep working. */
__attribute__((noinline)) static unsigned f_plain_int_to_float(int v)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.f32.s32 s0, s0\n\tvmov %0, s0" : "=r"(r) : "r"(v) : "s0");
#else
  float f = (float)v;
  memcpy(&r, &f, sizeof r);
#endif
  return r;
}

__attribute__((noinline)) static unsigned f_plain_float_to_int(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.s32.f32 s0, s0\n\tvmov %0, s0" : "=r"(r) : "r"(bits) : "s0");
#else
  float v;
  memcpy(&v, &bits, sizeof v);
  r = (unsigned)(int)v;
#endif
  return r;
}

__attribute__((noinline)) static unsigned f_half_rt(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvtb.f16.f32 s0, s0\n\tvcvtb.f32.f16 s0, s0\n\tvmov %0, s0"
                   : "=r"(r)
                   : "r"(bits)
                   : "s0");
#else
  r = bits;
#endif
  return r;
}

__attribute__((noinline)) static unsigned f_half_top_rt(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvtt.f16.f32 s0, s0\n\tvcvtt.f32.f16 s0, s0\n\tvmov %0, s0"
                   : "=r"(r)
                   : "r"(bits)
                   : "s0");
#else
  r = bits;
#endif
  return r;
}

int main(void)
{
  /* binary16 -> single: 0x4100 is 1.25 * 2^1, 0x3c00 is 1, 0x3800 is 1/2,
   * 0xc100 is -2.5, 0x4240 is 1.5625 * 2 */
  printf("%x\n", f_half(0x4100u));
  printf("%x\n", f_half(0x3c00u));
  printf("%x\n", f_half(0x3800u));
  printf("%x\n", f_half(0xc100u));
  printf("%x\n", f_half(0x4240u));
  printf("%x\n", f_half_other(0x3c00u));
  printf("%x\n", f_half_high(0x4240u));
  printf("%x %x\n", f_half_cond(0x4100u, 1), f_half_cond(0x4100u, 0));

  /* single -> fixed-point integer, and back */
  printf("%x\n", f_fixed2(10));
  printf("%x\n", f_fixed2(-10));
  printf("%x\n", f_fixed1(3));
  printf("%x\n", f_fixed31(1));
  printf("%x\n", f_fixed32(1));
  printf("%x\n", f_fixed_u32(20));
  printf("%x\n", f_to_fixed2(0x40200000u));  /* 2.5 * 4 */
  printf("%x\n", f_to_fixed2(0xc0200000u));  /* -2.5 * 4 */
  printf("%x\n", f_to_fixed2_high(0x40200000u));
  printf("%x\n", f_to_fixed_u32(0x40200000u)); /* 2.5 * 8 */

  printf("%x\n", f_plain_int_to_float(5));
  printf("%x\n", f_plain_float_to_int(0x40200000u));
  printf("%x\n", f_half_rt(0x40200000u));
  printf("%x\n", f_half_top_rt(0x40200000u));
  return 0;
}
