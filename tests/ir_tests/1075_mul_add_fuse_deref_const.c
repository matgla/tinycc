#include <stdio.h>

#ifdef __TINYC__
/* Sibling defect (docs/bugs/mul-const-add-fuse-deref-imm.md), not the
 * thumb_try_mul_by_const_mop bug: at -O0 a volatile deref makes the
 * codegen MUL+ADD fusion peephole fire, and it takes the deref's
 * MACH_OP_IMM address (0x20000000 = 2^29) as the constant instead of
 * loading through it.  At -O1 and up the MLA pass converts the MUL+ADD
 * first and handles the deref correctly, so only -O0 is xfail. */
__attribute__((noinline)) int fuse_vol(int x, int b)
{
  return (int)((unsigned)x * (unsigned)*(volatile int *)0x20000000) + b;
}
__attribute__((noinline)) int fuse_vol_rev(int x, int b)
{
  return b + (int)((unsigned)*(volatile int *)0x20000000 * (unsigned)x);
}
__attribute__((noinline)) int rd(void) { return *(int *)0x20000000; }
#endif

int main(void)
{
#ifdef __TINYC__
  printf("%d\n", fuse_vol(7, 100) == (int)((unsigned)7 * (unsigned)rd()) + 100);
  printf("%d\n", fuse_vol_rev(7, 100) == (int)((unsigned)rd() * (unsigned)7) + 100);
#else
  printf("1\n1\n");
#endif
  return 0;
}
