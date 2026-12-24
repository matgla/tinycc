#include <stdio.h>

#ifdef __TINYC__
/* A read of a constant address is a MACH_OP_IMM with needs_deref: the
 * immediate is the address, not the value stored there.  Multiplying by
 * such a read must load the value first; it must not be decomposed as a
 * multiply by the address itself (0x20000000 = 2^29, 0x20000004 =
 * (2^27+1)*2^2, 0x20000008 = (2^26+1)*2^3).  Each case compares against
 * an independent read of the same address, so the memory content does
 * not matter. */
static inline int *adr(void) { return (int *)0x20000000; }

__attribute__((noinline)) int mul_abs(int x) { return (int)((unsigned)x * (unsigned)*(int *)0x20000000); }
__attribute__((noinline)) int mul_via_adr(int x) { return (int)((unsigned)x * (unsigned)*adr()); }
__attribute__((noinline)) int mul_vol(int x) { return (int)((unsigned)x * (unsigned)*(volatile int *)0x20000000); }
__attribute__((noinline)) int mul_off4(int x) { return (int)((unsigned)x * (unsigned)*(int *)0x20000004); }
__attribute__((noinline)) int mul_off8(int x) { return (int)((unsigned)x * (unsigned)*(int *)0x20000008); }
__attribute__((noinline)) int mul_reversed(int x) { return (int)((unsigned)*(int *)0x20000000 * (unsigned)x); }

__attribute__((noinline)) int rd(void) { return *(int *)0x20000000; }
__attribute__((noinline)) int rd_vol(void) { return *(volatile int *)0x20000000; }
__attribute__((noinline)) int rd4(void) { return *(int *)0x20000004; }
__attribute__((noinline)) int rd8(void) { return *(int *)0x20000008; }

/* Neighbouring cases that are correct even unfixed: the deref is the
 * variable operand and 8 is a genuine constant, and plain
 * multiply-by-constant of a variable. */
__attribute__((noinline)) int mul_deref_by_8(void) { return (int)((unsigned)*(int *)0x20000000 * 8u); }
__attribute__((noinline)) int genuine_const(int x) { return x * 8 + x * 12 + x * 28 + x * 3; }
#endif

int main(void)
{
#ifdef __TINYC__
  printf("%d\n", mul_abs(7) == (int)((unsigned)7 * (unsigned)rd()));
  printf("%d\n", mul_via_adr(7) == (int)((unsigned)7 * (unsigned)rd()));
  printf("%d\n", mul_vol(7) == (int)((unsigned)7 * (unsigned)rd_vol()));
  printf("%d\n", mul_off4(7) == (int)((unsigned)7 * (unsigned)rd4()));
  printf("%d\n", mul_off8(7) == (int)((unsigned)7 * (unsigned)rd8()));
  printf("%d\n", mul_reversed(7) == (int)((unsigned)rd() * (unsigned)7));
  printf("%d\n", mul_deref_by_8() == (int)((unsigned)rd() * 8u));
  printf("%d\n", genuine_const(5) == 5 * (8 + 12 + 28 + 3));
#else
  printf("1\n1\n1\n1\n1\n1\n1\n1\n");
#endif
  return 0;
}
