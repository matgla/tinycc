/* `ssa:loop_guard_elim` drops a loop guard although a computed goto enters the loop before it with another counter value. */
#include <stdio.h>
#ifdef __arm__
#define JUMP_TO(l) asm goto("b %l0" : : : : l)
#else
#define JUMP_TO(l) asm goto("jmp %l0" : : : : l)
#endif
__attribute__((noinline)) int g6_asmgoto(const signed char *v, int c) {
  int i, s = 0;
  for (i = 0; i < 3; i++) { if (c) JUMP_TO(L2); s += v[i]; }
L2:
  for (; i < 5; i += 4) s += v[i];
  if (i < 8) do { s += 1000; i++; } while (i < 8);
  return s * 100 + i;
}
int main(void) { signed char v[16]; int k; for (k = 0; k < 16; k++) v[k] = (signed char)k; printf("%d %d\n", g6_asmgoto(v, 0), g6_asmgoto(v, 1)); return 0; }
