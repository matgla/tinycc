/* docs/bugs/apply-args-prologue-offset-over-4095-ice.md:
 * __builtin_apply_args in a function whose frame pushes offset_to_args past
 * 4095 made the prologue's single add ip, fp|sp, #imm unencodable -> ICE. */
#include <stdio.h>
__attribute__((noinline)) int sum(int a, int b, int c, int d)
{ return a + b * 10 + c * 100 + d * 1000; }
__attribute__((noinline)) int fwd(int a, int b, int c, int d)
{
#ifdef __clang__
  return sum(a, b, c, d);
#else
  volatile char buf[4101];
  buf[0] = 1;
  buf[4100] = 2;
  __builtin_return(__builtin_apply((void (*)())sum, __builtin_apply_args(), 16));
#endif
}
int main(void) { printf("%d\n", fwd(1, 2, 3, 4)); return 0; }