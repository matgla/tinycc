/* find_induction_vars_ex: a `switch` or `asm goto` that enters the loop at its top skips the counter's init. */
#include <stdio.h>
#define NI __attribute__((noinline))
#define CASES case 0: return 1; case 2: return 5; case 3: return 6; case 4: return 8; case 5: return 11;
NI int g(int k) { int i = 90;  switch (k) { CASES case 6: i = 0; case 1: do i += 7; while (i < 100); }  return i; }
NI int h(int k) { int i = 900; switch (k) { CASES case 6: i = 0; case 1: do i += 7; while (i < 1000); } return i; }
int main(void) { printf("%d %d %d %d\n", g(1), g(6), h(1), h(6)); return 0; }
