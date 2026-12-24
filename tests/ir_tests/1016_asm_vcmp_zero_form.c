/* docs/bugs/asm-vcmp-zero-form-rejected.md: the inline assembler refused the
 * compare-with-zero form "vcmp.f32 s0, #0.0" ("invalid number syntax") and
 * "vcmp.f32 s0, #0" ("expected source VFP s register"); GNU as assembles both
 * to the opcode2=0101 encoding (eeb5 0a40).  The report's reproducer is kept
 * unchanged; the "#0" spelling and the register form are neighbours the fix
 * must keep right. */
#include <stdio.h>
#include <string.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif

/* Report's reproducer: vcmp.f32 s0, #0.0 sets Z (fpscr bit 30) for 0.0. */
__attribute__((noinline)) static unsigned f(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcmp.f32 s0, #0.0\n\tvmrs %0, fpscr\n\tlsr %0, %0, #30\n\tand %0, %0, #1"
                   : "=r"(r) : "r"(bits) : "s0", "cc");
#else
  float v;
  memcpy(&v, &bits, sizeof v);
  r = (v == 0.0f);
#endif
  return r;
}

/* The "#0" spelling of the same encoding. */
__attribute__((noinline)) static unsigned g(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcmp.f32 s0, #0\n\tvmrs %0, fpscr\n\tlsr %0, %0, #30\n\tand %0, %0, #1"
                   : "=r"(r) : "r"(bits) : "s0", "cc");
#else
  float v;
  memcpy(&v, &bits, sizeof v);
  r = (v == 0.0f);
#endif
  return r;
}

/* The two-register form must keep working: 0.0 vs 1.0 -> Z clear. */
__attribute__((noinline)) static unsigned h(void)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvmov s1, %2\n\tvcmp.f32 s0, s1\n\tvmrs %0, fpscr\n\tlsr %0, %0, #30\n\tand %0, %0, #1"
                   : "=r"(r) : "r"(0u), "r"(0x3f800000u) : "s0", "s1", "cc");
#else
  r = 0;
#endif
  return r;
}

int main(void)
{
  unsigned a = f(0u);
  unsigned b = f(0x3f800000u);
  printf("%u %u\n", a, b);
  printf("%u %u\n", g(0u), g(0x3f800000u));
  printf("%u\n", h());
  return 0;
}