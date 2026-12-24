/* docs/bugs/asm-ubfx-uxtab-mnemonics-unknown.md: the inline assembler had no
 * token and no encoder for ubfx, uxtab, uxtah, sxtab and sxtah, so an asm
 * statement using them stopped with "asm_opcode: unknown token ..." /
 * "error: known instruction expected". GNU as assembles all five
 * (ubfx r0, r1, #4, #8 = f3c1 1007, uxtab = fa51 f082, uxtah = fa11 f082,
 * sxtab = fa41 f082, sxtah = fa01 f082); sbfx and the *16 extend-and-add
 * forms were already accepted. The report's reproducers are kept unchanged;
 * the uxtah / sxtab neighbours and the already-working sbfx keep the fix
 * from being too broad. */
#include <stdio.h>

/* Report's reproducer: ubfx %0, %1, #4, #8 of 0x12345678 is bits [4..11]. */
__attribute__((noinline)) static unsigned f_ubfx(unsigned x)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("ubfx %0, %1, #4, #8" : "=r"(r) : "r"(x));
#else
  r = (x >> 4) & 0xffu;
#endif
  return r;
}

/* Report's reproducer: uxtab %0, %1, %2 = a + zero-extended low byte of b. */
__attribute__((noinline)) static unsigned f_uxtab(unsigned a, unsigned b)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("uxtab %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
#else
  r = a + (b & 0xffu);
#endif
  return r;
}

/* Report's reproducer: sxtah %0, %1, %2 = a + sign-extended halfword of b. */
__attribute__((noinline)) static unsigned g_sxtah(unsigned a, unsigned b)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("sxtah %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
#else
  r = a + (unsigned)(int)(short)(unsigned short)b;
#endif
  return r;
}

/* Neighbour: uxtah, the unsigned halfword sibling of uxtab16. */
__attribute__((noinline)) static unsigned f_uxtah(unsigned a, unsigned b)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("uxtah %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
#else
  r = a + (b & 0xffffu);
#endif
  return r;
}

/* Neighbour: sxtab, the signed byte sibling of sxtab16. */
__attribute__((noinline)) static unsigned f_sxtab(unsigned a, unsigned b)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("sxtab %0, %1, %2" : "=r"(r) : "r"(a), "r"(b));
#else
  r = a + (unsigned)(int)(signed char)(unsigned char)b;
#endif
  return r;
}

/* The neighbouring sbfx (already accepted before the fix) must keep working:
 * sign-extend bits [4..11] of x. */
__attribute__((noinline)) static unsigned f_sbfx(unsigned x)
{
  unsigned r;
#ifdef __arm__
  __asm__ volatile("sbfx %0, %1, #4, #8" : "=r"(r) : "r"(x));
#else
  r = (x >> 4) & 0xffu; /* 0x67: bit 7 clear, so no sign extension here */
#endif
  return r;
}

int main(void)
{
  printf("%x\n", f_ubfx(0x12345678u));                              /* 67 */
  printf("%u %u\n", f_uxtab(100u, 0x1ffu), f_sxtab(100u, 0x1ffu));  /* 355 99 */
  printf("%u %u\n", f_uxtah(100u, 0xffffu), g_sxtah(100u, 0xffffu));/* 65635 99 */
  printf("%x\n", f_sbfx(0x12345678u));                              /* 67 */
  return 0;
}