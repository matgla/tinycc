#include <stdio.h>

#ifdef __TINYC__
/* A read of a constant address is an IMM32 operand with is_lval: the
 * immediate is the address, not the value stored there.  deref_indexed
 * (SSA and flat) and disp fusion must not take such an operand as a
 * constant displacement or shift amount: `p + *(int *)8` must read
 * memory at 8, not use 8 as the offset.  Each case computes the base
 * pointer in main from an independent read of the same address, so the
 * correct result is the array element at the base, whatever the memory
 * at the constant address holds.  The host cannot read address 8, so
 * the __TINYC__ guard keeps gcc's .expect generation safe. */
#define N __attribute__((noinline))

int a[4] = {1, 2, 3, 4};
int b[4] = {10, 20, 30, 40};

N int rd8(void) { return *(volatile int *)8; }
N int rd1(void) { return *(volatile int *)1; }

N int f_xor(char *p, int v) { return v ^ *(int *)(p + *(int *)8); }
N int f_xor_vol(char *p, int v) { return v ^ *(int *)(p + *(volatile int *)8); }
N int f_load(char *p) { return *(int *)(p + *(int *)8); }
N void f_store(char *p, int v) { *(int *)(p + *(int *)8) = v; }
N int f_mirror(char *p, int v) { return v ^ *(int *)((*(int *)8) + p); }
/* Shift-amount form: the value at 1 is large, so the shift amount is
 * masked to 5 bits by the ARM shift instruction; main computes the base
 * with the same independent read, so the correct load lands on a[0]
 * however the masking lands, while taking 1 as the scale does not. */
N int f_shift(char *p, int v, int i) { return v ^ *(int *)(p + (i << *(int *)1)); }

/* Neighbouring cases that are correct unfixed: a genuine constant
 * displacement and a genuine constant shift amount. */
N int f_genuine(char *p, int v) { return v ^ *(int *)(p + 8); }
N int f_shift_const(char *p, int v, int i) { return v ^ *(int *)(p + (i << 2)); }
#endif

int main(void)
{
#ifdef __TINYC__
  char *pa = (char *)((unsigned)a - rd8());
  char *pb = (char *)((unsigned)b - rd8());
  printf("%d\n", f_xor(pa, 5) == (5 ^ a[0]));
  printf("%d\n", f_xor_vol(pa, 5) == (5 ^ a[0]));
  printf("%d\n", f_load(pa) == a[0]);
  f_store(pb, 99);
  printf("%d\n", b[0] == 99 && b[1] == 20);
  printf("%d\n", f_mirror(pa, 5) == (5 ^ a[0]));
  {
    char *ps = (char *)((unsigned)a - (1u << rd1()));
    printf("%d\n", f_shift(ps, 5, 1) == (5 ^ a[0]));
  }
  printf("%d\n", f_genuine((char *)((unsigned)a - 8), 5) == (5 ^ a[0]));
  printf("%d\n", f_shift_const((char *)((unsigned)a - (1 << 2)), 5, 1) == (5 ^ a[0]));
#else
  printf("1\n1\n1\n1\n1\n1\n1\n1\n");
#endif
  return 0;
}
