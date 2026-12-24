/* __attribute__((__naked__)) must set the naked flag like `naked`:
 * a naked body reads its 5th argument from [sp], which a normal
 * prologue would clobber. On x86_64 hosts there is no such asm, so
 * the fallback returns the 5th argument directly. */
#include <stdio.h>

#ifdef __x86_64__
__attribute__((noinline)) int f5_underscored(int a, int b, int c, int d, int e)
{
  return e;
}
__attribute__((noinline)) int f5_plain(int a, int b, int c, int d, int e)
{
  return e;
}
#else
__attribute__((noinline, __naked__)) int f5_underscored(int a, int b, int c, int d, int e)
{
  __asm__("ldr r0, [sp]\n bx lr");
}
__attribute__((noinline, naked)) int f5_plain(int a, int b, int c, int d, int e)
{
  __asm__("ldr r0, [sp]\n bx lr");
}
#endif

#if __has_attribute(__naked__)
#define HAS_NAKED_UNDERSCORED 1
#else
#define HAS_NAKED_UNDERSCORED 0
#endif
#if __has_attribute(naked)
#define HAS_NAKED_PLAIN 1
#else
#define HAS_NAKED_PLAIN 0
#endif

int main(void)
{
  volatile int a = 1, b = 2, c = 3, d = 4, e = 55;
  volatile int e2 = 66;
  printf("%d %d %d %d\n", f5_underscored(a, b, c, d, e), f5_plain(a, b, c, d, e2),
         HAS_NAKED_UNDERSCORED, HAS_NAKED_PLAIN);
  return 0;
}
