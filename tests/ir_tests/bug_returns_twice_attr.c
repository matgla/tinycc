/* docs/bugs: returns-twice-attribute-ignored-name-list */
#include <stdio.h>
#include <setjmp.h>
extern int my_setjmp(jmp_buf) __asm__("setjmp") __attribute__((returns_twice));
static jmp_buf env;
volatile int vs;
__attribute__((noinline)) void sink(int v) { vs += v; }
__attribute__((noinline)) unsigned run(int p, int q) {
  unsigned s = 0;
  int a0 = p * 3 + 0; int a1 = p * 3 + 1; int a2 = p * 3 + 2; int a3 = p * 3 + 3; int a4 = p * 3 + 4; int a5 = p * 3 + 5; int a6 = p * 3 + 6; int a7 = p * 3 + 7; int a8 = p * 3 + 8; int a9 = p * 3 + 9; int a10 = p * 3 + 10; int a11 = p * 3 + 11; int a12 = p * 3 + 12; int a13 = p * 3 + 13; int a14 = p * 3 + 14; int a15 = p * 3 + 15; int a16 = p * 3 + 16; int a17 = p * 3 + 17; int a18 = p * 3 + 18; int a19 = p * 3 + 19; int a20 = p * 3 + 20; int a21 = p * 3 + 21; int a22 = p * 3 + 22; int a23 = p * 3 + 23;
  if (my_setjmp(env) != 0) { s = s * 31 + a0; s = s * 31 + a1; s = s * 31 + a2; s = s * 31 + a3; s = s * 31 + a4; s = s * 31 + a5; s = s * 31 + a6; s = s * 31 + a7; s = s * 31 + a8; s = s * 31 + a9; s = s * 31 + a10; s = s * 31 + a11; s = s * 31 + a12; s = s * 31 + a13; s = s * 31 + a14; s = s * 31 + a15; s = s * 31 + a16; s = s * 31 + a17; s = s * 31 + a18; s = s * 31 + a19; s = s * 31 + a20; s = s * 31 + a21; s = s * 31 + a22; s = s * 31 + a23; return s; }
  { int b0 = q * 7 ^ 0; int b1 = q * 7 ^ 1; int b2 = q * 7 ^ 2; int b3 = q * 7 ^ 3; int b4 = q * 7 ^ 4; int b5 = q * 7 ^ 5; int b6 = q * 7 ^ 6; int b7 = q * 7 ^ 7; int b8 = q * 7 ^ 8; int b9 = q * 7 ^ 9; int b10 = q * 7 ^ 10; int b11 = q * 7 ^ 11; int b12 = q * 7 ^ 12; int b13 = q * 7 ^ 13; int b14 = q * 7 ^ 14; int b15 = q * 7 ^ 15; int b16 = q * 7 ^ 16; int b17 = q * 7 ^ 17; int b18 = q * 7 ^ 18; int b19 = q * 7 ^ 19; int b20 = q * 7 ^ 20; int b21 = q * 7 ^ 21; int b22 = q * 7 ^ 22; int b23 = q * 7 ^ 23; sink(b0); sink(b1); sink(b2); sink(b3); sink(b4); sink(b5); sink(b6); sink(b7); sink(b8); sink(b9); sink(b10); sink(b11); sink(b12); sink(b13); sink(b14); sink(b15); sink(b16); sink(b17); sink(b18); sink(b19); sink(b20); sink(b21); sink(b22); sink(b23); sink(b0); sink(b1); sink(b2); sink(b3); sink(b4); sink(b5); sink(b6); sink(b7); sink(b8); sink(b9); sink(b10); sink(b11); sink(b12); sink(b13); sink(b14); sink(b15); sink(b16); sink(b17); sink(b18); sink(b19); sink(b20); sink(b21); sink(b22); sink(b23); longjmp(env, 1); }
}
int main(void) { printf("%u\n", run(5, 9)); return 0; }
