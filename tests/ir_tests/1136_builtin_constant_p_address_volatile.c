/* __builtin_constant_p of an address / volatile element.
 * The address of a named object (an array decaying to a pointer, or a
 * function designator) is not a compile-time constant, and neither is a
 * volatile element of a read-only array.  tcc answered 1 for ga, fn and
 * cv[1] (only &g was 0, because & marks the symbol addrtaken).
 * Neighbouring cases that really are constants must stay 1: literals,
 * constant expressions, a string literal and its subscript, and a const
 * (non-volatile) array element. */
#include <stdio.h>
int g;
int ga[4];
volatile int vg;
const int ci = 7;
const int ca[2] = {1, 2};
const volatile int cv[2] = {1, 2};
void fn(void) {}

int main(void)
{
  printf("%d %d %d %d\n", __builtin_constant_p(&g), __builtin_constant_p(ga),
         __builtin_constant_p(fn), __builtin_constant_p(cv[1]));
  printf("%d %d %d %d\n", __builtin_constant_p(42), __builtin_constant_p(1 + 2),
         __builtin_constant_p("hi"), __builtin_constant_p("hi"[0]));
  printf("%d %d %d %d\n", __builtin_constant_p(ci), __builtin_constant_p(ca[1]),
         __builtin_constant_p(g), __builtin_constant_p(vg));
  printf("%d %d %d %d\n", __builtin_constant_p(&ci), __builtin_constant_p(&ca),
         __builtin_constant_p(ga[0]), __builtin_constant_p(&ga[0]));
  return 0;
}
