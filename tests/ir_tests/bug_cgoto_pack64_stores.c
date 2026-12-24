/* pack64_from_stack_stores forwards two word stores over a label that only `goto *p` reaches. */
#include <stdio.h>
#include <stdint.h>
typedef union { struct { uint32_t lo, hi; } s; uint64_t ll; } U;
__attribute__((noinline)) uint64_t f(uint32_t a, uint32_t b, int i) {
  static void *t[] = { &&A, &&B };
  U u = { .s = { 7, 8 } };
  goto *t[i];
A:
  u = (U){ .s = { a, b } };
B:
  return u.ll;
}
int main(void) {
  printf("%llx\n", (unsigned long long)f(5, 2, 0));
  printf("%llx\n", (unsigned long long)f(5, 2, 1));
  return 0;
}
