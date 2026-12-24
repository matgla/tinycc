/* `ssa:loop_guard_elim` drops a loop guard although a computed goto enters the loop before it with another counter value. */
#include <stdio.h>
static void *lab[1];
__attribute__((noinline)) int k7(int c) {
  int i, s = 0;
  lab[0] = &&M;
  i = 0;
  if (i < 7) do { s += 1; M: i++; } while (i < 7);
  if (i < 12) do { s += 100; i++; } while (i < 12);
  if (c == 1) { c = 0; i = 20; goto *lab[0]; }
  return s * 100 + i;
}
int main(void) { printf("%d\n", k7(0)); printf("%d\n", k7(1)); return 0; }
