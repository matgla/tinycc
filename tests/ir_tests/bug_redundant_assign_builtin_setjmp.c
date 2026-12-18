/* redundant_var_assign took the SETJMP that defines r for a plain copy and NOPed it when r was
 * assigned again: the longjmp then jumped through an unset buffer (-O1 up).  The pass is retired;
 * this keeps the shape covered. */
#include <stdio.h>
static void *jb[5];
__attribute__((noinline)) void jump(void) { __builtin_longjmp(jb, 1); }
__attribute__((noinline)) int f(void)
{
  static volatile int n;
  static volatile int vg = 10;
  int r, t;
  n = 0;
  r = __builtin_setjmp(jb);
  r = vg + 5;
  t = r + 2;
  if (++n < 3)
    jump();
  return n * 100 + t;
}
int main(void)
{
  printf("%d\n", f());
  return 0;
}
