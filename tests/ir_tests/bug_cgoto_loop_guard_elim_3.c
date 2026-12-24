/* `ssa:loop_guard_elim` drops a loop guard although a computed goto enters the loop before it with another counter value. */
#include <stdio.h>
__attribute__((noinline)) int k(int c) {
  int i = 0, s = 0;
top:
  switch (c) {
  case 0:
    i = 0;
    if (i < 7)
      do {
        s += 1;
      case 3:
        i++;
      } while (i < 7);
    if (i < 12)
      do {
        s += 100;
        i++;
      } while (i < 12);
    if (c == 0) {
      c = 3;
      i = 20;
      goto top;
    }
    break;
  case 1: s += 11; break;
  case 2: s += 22; break;
  case 4: s += 44; break;
  case 5: s += 55; break;
  case 6: s += 66; break;
  default:
    break;
  }
  return s * 100 + i;
}
int main(void) {
  printf("%d\n", k(0));
  printf("%d\n", k(5));
  return 0;
}
