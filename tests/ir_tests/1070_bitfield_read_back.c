/* ssa:fold reads a bit-field back from the value just inserted in its word
 * (fold_demanded_source): only when no other part of the word is asked for,
 * and cut to the field's width. */
#include <stdio.h>

#define FIELDS(N, A, B, C)                                                                                             \
  struct S##N                                                                                                          \
  {                                                                                                                    \
    unsigned a : A, b : B, c : C;                                                                                      \
  };                                                                                                                   \
  struct S##N g##N = {1, 2, 3};                                                                                        \
  __attribute__((noinline)) unsigned rmw##N(unsigned x)                                                                \
  {                                                                                                                    \
    struct S##N s = g##N;                                                                                              \
    s.b += x;                                                                                                          \
    s.a = s.b;                                                                                                         \
    s.b %= 15;                                                                                                         \
    s.c = s.b ^ x;                                                                                                     \
    return s.a * 31 + s.b * 7 + s.c;                                                                                   \
  }                                                                                                                    \
  __attribute__((noinline)) unsigned want##N(unsigned x)                                                               \
  {                                                                                                                    \
    volatile unsigned ma = (1u << A) - 1, mb = (1u << B) - 1, mc = (1u << C) - 1;                                      \
    unsigned b = (2 + x) & mb, a = b & ma;                                                                             \
    b = (b % 15) & mb;                                                                                                 \
    return a * 31 + b * 7 + ((b ^ x) & mc);                                                                            \
  }
FIELDS(1, 6, 11, 15)
FIELDS(2, 8, 8, 16)
FIELDS(3, 1, 30, 1)
FIELDS(4, 16, 8, 8)
FIELDS(5, 5, 6, 3)

/* the read spans more than the inserted field */
__attribute__((noinline)) unsigned spans(unsigned x, unsigned y)
{
  unsigned w = ((x & 0x3f) << 6) | (y & 0x3f);
  return ((w >> 4) & 0xff) * 1000 + ((w >> 6) & 0xff);
}

/* arms that overlap: neither may be dropped */
__attribute__((noinline)) unsigned overlap(unsigned x, unsigned y)
{
  unsigned w = (x << 4) | (y & 0xff);
  return ((w >> 6) & 0x1f) * 100 + (w & 0xf);
}

/* the shift throws bits out of the word: the field is what is left */
__attribute__((noinline)) unsigned shifted_out(unsigned x, unsigned y)
{
  unsigned w = (x << 28) | (y & 0xffff);
  return (w >> 28) * 10 + ((w >> 24) & 0xff);
}

/* the top field, read with one shift */
__attribute__((noinline)) unsigned top(unsigned x, unsigned y)
{
  unsigned w = (x << 17) | (y & 0x1ffff);
  return (w >> 17) * 10 + (w >> 18);
}

/* the field is the top of a value, shifted right into place; the second read
 * also asks for a bit the shift filled with zero */
__attribute__((noinline)) unsigned shifted_down(unsigned x, unsigned y)
{
  unsigned w = (y & 0xc0000000u) | (x >> 2), v = (y & 0x80000000u) | (x >> 2);
  return (w & 0x3fffffffu) + ((w >> 4) & 0xffu) + (v & 0x7fffffffu);
}

int main(void)
{
  static const unsigned v[] = {0, 1, 13, 14, 63, 64, 255, 1000, 2046, 65535, 0x12345678, 0x7fffffff, 0xfffffffd, 0xffffffff};
  int bad = 0;
  for (unsigned i = 0; i < sizeof v / sizeof *v; i++)
  {
    unsigned x = v[i];
    bad += rmw1(x) != want1(x);
    bad += rmw2(x) != want2(x);
    bad += rmw3(x) != want3(x);
    bad += rmw4(x) != want4(x);
    bad += rmw5(x) != want5(x);
  }
  printf("bad %d\n", bad);
  printf("%u %u\n", spans(0x2b, 0x35), spans(0xffffffff, 0));
  printf("%u %u\n", overlap(0x155, 0xc3), overlap(0x2a, 0x81));
  printf("%u %u\n", shifted_out(0x1f, 0xabcd1234), shifted_out(0x25, 0xffffffff));
  printf("%u %u\n", top(0x12345, 0x1ffff), top(0xffffffff, 0));
  printf("%u %u\n", shifted_down(0x87654321, 0xffffffff), shifted_down(0xffffffff, 0));
  return 0;
}
