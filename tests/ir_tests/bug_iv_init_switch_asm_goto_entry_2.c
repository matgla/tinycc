/* find_induction_vars_ex: a `switch` or `asm goto` that enters the loop at its top skips the counter's init. */
#include <stdio.h>
#ifdef __arm__
#define J "b.w %l0"
#else
#define J "jmp %l0"
#endif
__attribute__((noinline)) int h(int k)
{
  int i = 900;
  if (k) goto a;
  __asm__ goto(J :::: b);
a: i = 0;
b: do i += 7; while (i < 1000);
  return i;
}
int main(void) { printf("%d %d\n", h(0), h(1)); return 0; }
