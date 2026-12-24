/* docs/bugs/asm-vldr-vstr-vabs-vsqrt-rejected.md: the inline assembler had no
 * vldr / vstr / vabs / vsqrt mnemonics ("asm_opcode: unknown token vldr" /
 * "known instruction expected").  The encoders already existed (th_vldr /
 * th_vstr through vfp_ldst_emit); the parser lacked the mnemonics, and vabs /
 * vsqrt also needed table entries.  The report's reproducer is kept unchanged;
 * the vabs / vsqrt cases, a negative-offset vldr and a .f32-suffixed form keep
 * the fix from being too broad. */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif

/* Report's reproducer, unchanged: vldr with an immediate offset. */
__attribute__((noinline)) float load2(const float *p)
{
  float r;
#ifdef __arm__
  __asm__("vldr s14, [%1, #4]\n\tvmov %0, s14" : "=r"(r) : "r"(p) : "s14", "memory");
#else
  r = p[1];
#endif
  return r;
}

/* Report's reproducer, unchanged: vstr to [Rn]. */
__attribute__((noinline)) void store0(float *p, float v)
{
#ifdef __arm__
  __asm__("vmov s14, %1\n\tvstr s14, [%0]" : : "r"(p), "r"(v) : "s14", "memory");
#else
  p[0] = v;
#endif
}

/* vabs.f32: clears the sign. */
__attribute__((noinline)) float absv(float v)
{
  float r;
#ifdef __arm__
  __asm__("vmov s14, %1\n\tvabs.f32 s14, s14\n\tvmov %0, s14" : "=r"(r) : "r"(v) : "s14");
#else
  r = v < 0.0f ? -v : v;
#endif
  return r;
}

/* vsqrt.f32. */
__attribute__((noinline)) float sqrts(float v)
{
  float r;
#ifdef __arm__
  __asm__("vmov s14, %1\n\tvsqrt.f32 s14, s14\n\tvmov %0, s14" : "=r"(r) : "r"(v) : "s14");
#else
  /* Newton iteration: the host link has no libm. */
  float x = v;
  if (v > 0.0f)
    for (int i = 0; i < 40; i++)
      x = 0.5f * (x + v / x);
  r = x;
#endif
  return r;
}

/* vldr with a negative immediate and the .f32-suffixed form. */
__attribute__((noinline)) float loadm4(const float *p)
{
  float r;
#ifdef __arm__
  __asm__("vldr.f32 s14, [%1, #-4]\n\tvmov %0, s14" : "=r"(r) : "r"(p) : "s14", "memory");
#else
  r = p[-1];
#endif
  return r;
}

int main(void)
{
  float a[2] = {1.0f, 3.5f};
  float b[2] = {7.25f, 9.5f};
  printf("%.3f\n", (double)load2(a));
  store0(a, 2.0f);
  printf("%.3f\n", (double)a[0]);
  printf("%.3f\n", (double)absv(-2.5f));
  printf("%.3f\n", (double)sqrts(9.0f));
  printf("%.3f\n", (double)loadm4(b + 1));
  return 0;
}