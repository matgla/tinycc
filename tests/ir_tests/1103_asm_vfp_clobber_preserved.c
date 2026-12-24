/* docs/bugs/asm-vfp-clobber-recorded-as-core-register.md: an inline-asm
 * clobber of a callee-saved VFP register (s16-s31 / d8-d15) was not saved
 * around the asm body, so a value the caller kept in that register was
 * destroyed by the clobbering asm.  The report's reproducer is f_s16 below:
 * it puts 42 in s16, calls clob_s16 (whose asm clobbers s16), and reads s16
 * back -- 42 only if clob_s16's prolog/epilog preserve s16.
 *
 * f_two checks two non-contiguous callee-saved registers (s16 and s31): the
 * VFP save must be per contiguous run, not one transfer starting at s16.
 * f_d8 checks a "d8" clobber, which covers both halves s16 and s17.
 * f_low is the report's second symptom: clobbering s0-s15 (caller-saved) must
 * not take r0-r15 away from the "=r" operand allocation.  f_s0 keeps a plain
 * caller-saved clobber working. */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-mfloat-abi=hard -mfpu=fpv5-sp-d16")
#endif

#ifdef __arm__
__attribute__((noinline)) void clob_s16(void)
{
  __asm__ volatile("vmov s16, %0" : : "r"(0) : "s16");
}

__attribute__((noinline)) int f_s16(void)
{
  int r;
  __asm__ volatile("vmov s16, %1\n\tbl clob_s16\n\tvmov %0, s16" : "=r"(r) : "r"(42)
                   : "r0", "r1", "r2", "r3", "r12", "lr", "s16", "memory");
  return r;
}

__attribute__((noinline)) void clob_s16_s31(void)
{
  __asm__ volatile("vmov s16, %0\n\tvmov s31, %0" : : "r"(0) : "s16", "s31");
}

__attribute__((noinline)) void f_two(int *oa, int *ob)
{
  int a, b;
  __asm__ volatile("vmov s16, %2\n\tvmov s31, %3\n\tbl clob_s16_s31\n\tvmov %0, s16\n\tvmov %1, s31"
                   : "=r"(a), "=r"(b)
                   : "r"(111), "r"(222)
                   : "r0", "r1", "r2", "r3", "r12", "lr", "s16", "s31", "memory");
  *oa = a;
  *ob = b;
}

__attribute__((noinline)) void clob_d8(void)
{
  __asm__ volatile("vmov s16, %0\n\tvmov s17, %0" : : "r"(0) : "d8");
}

__attribute__((noinline)) void f_d8(int *oa, int *ob)
{
  int a, b;
  __asm__ volatile("vmov s16, %2\n\tvmov s17, %3\n\tbl clob_d8\n\tvmov %0, s16\n\tvmov %1, s17"
                   : "=r"(a), "=r"(b)
                   : "r"(333), "r"(444)
                   : "r0", "r1", "r2", "r3", "r12", "lr", "d8", "memory");
  *oa = a;
  *ob = b;
}

__attribute__((noinline)) int f_low(int x)
{
  int r;
  __asm__ volatile("mov %0, %1" : "=r"(r) : "r"(x)
                   : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15");
  return r;
}

__attribute__((noinline)) int f_s0(int x)
{
  int r;
  __asm__ volatile("vmov s0, %1\n\tvmov %0, s0" : "=r"(r) : "r"(x) : "s0");
  return r;
}
#else
__attribute__((noinline)) int f_s16(void) { return 42; }
__attribute__((noinline)) void f_two(int *a, int *b) { *a = 111; *b = 222; }
__attribute__((noinline)) void f_d8(int *a, int *b) { *a = 333; *b = 444; }
__attribute__((noinline)) int f_low(int x) { return x; }
__attribute__((noinline)) int f_s0(int x) { return x; }
#endif

int main(void)
{
  int a, b;
  printf("%d\n", f_s16());
  f_two(&a, &b);
  printf("%d %d\n", a, b);
  f_d8(&a, &b);
  printf("%d %d\n", a, b);
  printf("%d\n", f_low(77));
  printf("%d\n", f_s0(55));
  return 0;
}
