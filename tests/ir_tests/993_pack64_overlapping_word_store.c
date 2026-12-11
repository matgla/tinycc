#include <stdio.h>
#include <stdint.h>

/* pack64_from_stack_stores must not look past a direct 32-bit stack STORE
 * whose [off, off+4) partially overlaps the 8 bytes the INT64 LOAD reads:
 * a packed member at offset 2 (or 1) of the slot spans both halves, and
 * its store is lost when the LOAD is rewritten as PACK64(lo, hi). */

typedef union {
  struct __attribute__((packed)) { uint16_t x; uint32_t m; uint16_t y; } p;
  uint64_t ll;
} PackedU;

/* Same shape with the word one byte into the slot. */
typedef union {
  struct __attribute__((packed)) { uint8_t a; uint32_t m; } q;
  uint64_t ll;
} PackedU2;

/* The shape the pass is meant for: two independent word halves. */
typedef union {
  struct { uint32_t lo, hi; } s;
  uint64_t ll;
} WordU;

__attribute__((noinline)) uint64_t f(uint32_t a, uint32_t b) {
  PackedU u = { .p = { .m = a * b } };
  return u.ll;
}

__attribute__((noinline)) uint64_t f2(uint32_t a) {
  PackedU2 u = { .q = { .m = a } };
  return u.ll;
}

__attribute__((noinline)) uint64_t g(uint32_t a, uint32_t b) {
  WordU u = { .s = { 0, 0 } };
  u.s.lo = a;
  u.s.hi = b;
  return u.ll;
}

/* An unrelated slot written between the two word halves: the backward scan
 * must still look past it (its offset does not overlap the 8 bytes read). */
__attribute__((noinline)) uint64_t h(uint32_t a, uint32_t b, uint32_t c) {
  WordU u = { .s = { 0, 0 } };
  uint32_t t = c;
  u.s.lo = a;
  t = t + 7;
  u.s.hi = b;
  return u.ll + t;
}

int main(void) {
  printf("%llx\n", (unsigned long long)f(0x12345, 0x679));
  printf("%llx\n", (unsigned long long)f2(0x11223344));
  printf("%llx\n", (unsigned long long)g(0xAAAABBBB, 0xCCCCDDDD));
  printf("%llx\n", (unsigned long long)h(1, 2, 3));
  return 0;
}