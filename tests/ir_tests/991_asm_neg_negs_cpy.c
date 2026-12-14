/* docs/bugs/asm-neg-negs-cpy-mnemonics-unknown.md: GNU as unified-syntax
 * aliases neg/negs (rsb{s} Rd, Rm, #0) and cpy (mov Rd, Rm) were refused by
 * the inline assembler with "known instruction expected".  The report's
 * reproducer is kept unchanged; the neighbouring neg and cpy cases and the
 * real mnemonics rsb/mov keep the fix from being too broad. */
#include <stdio.h>

/* Report's reproducer: negs %0, %1 must compute -a. */
__attribute__((noinline)) static int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("negs %0, %1" : "=r"(r) : "r"(a) : "cc");
#else
  r = -a;
#endif
  return r;
}

/* neg: the same alias without the S suffix. */
__attribute__((noinline)) static int f_neg(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("neg %0, %1" : "=r"(r) : "r"(a));
#else
  r = -a;
#endif
  return r;
}

/* cpy: alias of mov Rd, Rm. */
__attribute__((noinline)) static int f_cpy(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("cpy %0, %1" : "=r"(r) : "r"(a));
#else
  r = a;
#endif
  return r;
}

/* The real mnemonics behind the aliases must keep working.  rsb reverses
 * the subtraction: rsb Rd, Rn, Rm computes Rm - Rn (which is why neg is
 * rsb Rd, Rm, #0 = 0 - Rm). */
__attribute__((noinline)) static int f_rsb(int a, int b)
{
  int r;
#ifdef __arm__
  __asm__ volatile("rsb %0, %1, %2" : "=r"(r) : "r"(b), "r"(a));
#else
  r = a - b;
#endif
  return r;
}

__attribute__((noinline)) static int f_mov(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("mov %0, %1" : "=r"(r) : "r"(a));
#else
  r = a;
#endif
  return r;
}

int main(void)
{
  printf("%d\n", f(5));        /* -5 */
  printf("%d\n", f_neg(5));    /* -5 */
  printf("%d\n", f_cpy(7));    /* 7 */
  printf("%d\n", f_rsb(5, 9)); /* -4 = 5 - 9 (rsb: Rm - Rn) */
  printf("%d\n", f_mov(7));    /* 7 */
  return 0;
}