#include <stdio.h>
#include <stdint.h>
typedef union { struct { uint32_t lo, hi; } s; uint64_t ll; } U;
__attribute__((noinline)) uint64_t f(uint32_t a, uint32_t b) {
  uint32_t v;
  U u = { .s = { 0, v = a * b } };
  v = v * 3;
  u.s.lo = v;
  return u.ll;
}
__attribute__((noinline)) uint64_t g(uint32_t a, uint32_t b) {
  uint32_t v;
  U u;
  u.s.lo = v = a + b;
  v = v * 5;
  u.s.hi = v;
  return u.ll;
}
int main(void) {
  printf("%llx\n", (unsigned long long)f(5, 2));
  printf("%llx\n", (unsigned long long)g(5, 2));
  return 0;
}
