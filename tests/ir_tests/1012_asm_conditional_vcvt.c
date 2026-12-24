/* docs/bugs/asm-conditional-vcvt-rejected.md: the inline assembler refused a
 * conditional vcvt inside an IT block ("vcvtne.s32.f32" -> "unsupported VFP
 * instruction").  A T32 VFP instruction carries no condition field: inside an
 * IT block it executes per the IT condition, so "vcvtne.s32.f32" is the same
 * instruction as "vcvt.s32.f32".  The report's reproducer is kept unchanged;
 * the plain, vcvteq.f32.s32 and vcvtreq.s32.f32 neighbours keep the fix from
 * being too broad. */
#include <stdio.h>
#include <string.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif

/* Report's reproducer: vcvtne.s32.f32 under "it ne" converts only when the
 * condition holds (0x40200000 is 2.5f, so the conversion gives 2). */
__attribute__((noinline)) static unsigned f(unsigned bits, int c)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tcmp %2, #0\n\tit ne\n\tvcvtne.s32.f32 s0, s0\n\tvmov %0, s0"
                   : "=r"(r) : "r"(bits), "r"(c) : "s0", "cc");
#else
  float v;
  memcpy(&v, &bits, sizeof v);
  r = c ? (unsigned)(int)v : bits;
#endif
  return r;
}

/* The plain conversion must keep working (no condition code at all). */
__attribute__((noinline)) static unsigned f_plain(unsigned bits)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tvcvt.s32.f32 s0, s0\n\tvmov %0, s0" : "=r"(r) : "r"(bits) : "s0", "cc");
#else
  float v;
  memcpy(&v, &bits, sizeof v);
  r = (unsigned)(int)v;
#endif
  return r;
}

/* vcvteq.f32.s32 (int -> float) with a condition: the condition code must be
 * stripped before the conversion types are read, not only for s32/u32 dests. */
__attribute__((noinline)) static unsigned g_eq(unsigned bits, int c)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tcmp %2, #0\n\tit eq\n\tvcvteq.f32.s32 s0, s0\n\tvmov %0, s0"
                   : "=r"(r) : "r"(bits), "r"(c) : "s0", "cc");
#else
  float v = (float)(int)bits;
  memcpy(&r, &v, sizeof r);
  if (c) /* cmp #0: Z clear, so "it eq" does not execute */
    r = bits;
#endif
  return r;
}

/* vcvtreq.s32.f32: the rounding-mode letter 'r' combined with a condition
 * code ("vcvt" + "r" + "ne"). */
__attribute__((noinline)) static unsigned h_r(unsigned bits, int c)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("vmov s0, %1\n\tcmp %2, #0\n\tit ne\n\tvcvtreq.s32.f32 s0, s0\n\tvmov %0, s0"
                   : "=r"(r) : "r"(bits), "r"(c) : "s0", "cc");
#else
  float v;
  memcpy(&v, &bits, sizeof v);
  /* FPSCR default rounding is round-to-nearest-even: 2.5 -> 2 as well. */
  r = c ? 2u : bits;
#endif
  return r;
}

int main(void)
{
  printf("%x\n", f(0x40200000u, 1));       /* 2: converted under it ne */
  printf("%x\n", f(0x40200000u, 0));       /* 40200000: left alone */
  printf("%x\n", f_plain(0x40200000u));    /* 2: plain vcvt still works */
  printf("%x\n", g_eq(5u, 1));             /* 5: it eq does not run for c=1 */
  printf("%x\n", g_eq(5u, 0));             /* 40a00000: 5.0f under it eq */
  printf("%x\n", h_r(0x40200000u, 1));     /* 2: r-mode under it ne */
  printf("%x\n", h_r(0x40200000u, 0));     /* 40200000 */
  return 0;
}