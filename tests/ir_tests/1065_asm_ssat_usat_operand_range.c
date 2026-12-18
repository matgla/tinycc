/* docs/bugs/asm-ssat-usat-operand-range-unchecked.md: the inline assembler
 * passed the saturation immediate and the shift amount straight to the
 * encoder with no range check.  `ssat Rd, #imm, Rn, asr #0` -- which GNU as
 * accepts and assembles as plain `ssat Rd, #imm, Rn` (f301 0007) -- became
 * ssat16, because sh=1 with a zero shift field is the SSAT16/USAT16 encoding:
 * valid source, a different instruction, a wrong result.  Out-of-range
 * operands wrapped into another valid instruction instead of being rejected
 * (that half of the report is locked by the tagged test
 * bug_asm_ssat_usat_invalid_operand_errors.c).  This test keeps the report's
 * reproducer plus the neighbouring valid spellings -- boundary immediates
 * (#32 ssat, #31 usat) and boundary shift amounts (#31) -- that the fix must
 * keep working, so a too-broad range check shows up here too. */
#include <stdio.h>

/* Report's reproducer: asr #0 assembles as plain ssat #8, so 0x50003
 * saturates to 127.  The unfixed compiler ran ssat16 instead. */
__attribute__((noinline)) static int f_asr0(int x)
{
  int r;
#ifdef __arm__
  __asm__ volatile("ssat %0, #8, %1, asr #0" : "=r"(r) : "r"(x));
#else
  r = x < -128 ? -128 : (x > 127 ? 127 : x);
#endif
  return r;
}

/* Plain ssat, no shift operand: saturate to the signed 8-bit range. */
__attribute__((noinline)) static int f_ssat(int x)
{
  int r;
#ifdef __arm__
  __asm__ volatile("ssat %0, #8, %1" : "=r"(r) : "r"(x));
#else
  r = x < -128 ? -128 : (x > 127 ? 127 : x);
#endif
  return r;
}

/* ssat with lsl #4: shift left first, then saturate. */
__attribute__((noinline)) static int f_ssat_lsl(int x)
{
  int r;
#ifdef __arm__
  __asm__ volatile("ssat %0, #8, %1, lsl #4" : "=r"(r) : "r"(x));
#else
  int v = x << 4;
  r = v < -128 ? -128 : (v > 127 ? 127 : v);
#endif
  return r;
}

/* ssat with asr #3: a non-zero ASR must keep working (not folded to lsl). */
__attribute__((noinline)) static int f_ssat_asr(int x)
{
  int r;
#ifdef __arm__
  __asm__ volatile("ssat %0, #16, %1, asr #3" : "=r"(r) : "r"(x));
#else
  int v = x >> 3;
  r = v < -32768 ? -32768 : (v > 32767 ? 32767 : v);
#endif
  return r;
}

/* Plain usat: saturate to the unsigned 16-bit range. */
__attribute__((noinline)) static int f_usat(int x)
{
  int r;
#ifdef __arm__
  __asm__ volatile("usat %0, #16, %1" : "=r"(r) : "r"(x));
#else
  unsigned u = (unsigned)x;
  r = u > 65535u ? 65535 : (int)u;
#endif
  return r;
}

/* Boundary immediate: ssat #32 (the largest legal ssat immediate) with the
 * boundary shift asr #31. */
__attribute__((noinline)) static int f_ssat_max(int x)
{
  int r;
#ifdef __arm__
  __asm__ volatile("ssat %0, #32, %1, asr #31" : "=r"(r) : "r"(x));
#else
  r = x >> 31; /* saturate to 32 bits is the identity */
#endif
  return r;
}

/* Boundary immediate: usat #31 (the largest legal usat immediate) with the
 * boundary shift lsl #31: 1 << 31 is negative as a signed value, so it saturates to 0. */
__attribute__((noinline)) static int f_usat_max(int x)
{
  int r;
#ifdef __arm__
  __asm__ volatile("usat %0, #31, %1, lsl #31" : "=r"(r) : "r"(x));
#else
  int v = (int)(((unsigned)x) << 31); /* usat reads its operand as signed: 0x80000000 is negative */
  r = v < 0 ? 0 : v;
#endif
  return r;
}

int main(void)
{
  printf("%d\n", f_asr0(0x50003));                      /* 127   */
  printf("%d %d\n", f_ssat(300), f_ssat(-300));         /* 127 -128 */
  printf("%d\n", f_ssat_lsl(10));                       /* 160 -> 127 */
  printf("%d\n", f_ssat_asr(0x50003));                  /* 40960 -> 32767 */
  printf("%d\n", f_usat(70000));                        /* 65535 */
  printf("%d\n", f_ssat_max(-5));                       /* -1 */
  printf("%d\n", f_usat_max(1));                        /* 0x80000000 is negative: 0 */
  return 0;
}