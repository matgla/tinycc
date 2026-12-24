/* ssa:slot_const: a byte or halfword read of a slot a word register was stored
 * to is an extract of that register; a narrow store keeps only its low bits. */
#include <stdio.h>
#define NI __attribute__((noinline))

union u { unsigned w; int i; signed char c[4]; unsigned char b[4]; short h[2]; unsigned short uh[2]; };
NI int all(unsigned x)
{
  union u v;
  v.w = x;
  return v.c[0] + 3 * v.c[1] + 5 * v.c[2] + 7 * v.c[3] + 11 * v.b[0] + 13 * v.b[1] + 17 * v.b[2] + 19 * v.b[3] +
         23 * v.h[0] + 29 * v.h[1] + 31 * v.uh[0] + 37 * v.uh[1];
}
NI int all_want(unsigned x)
{
  volatile union u v;
  v.w = x;
  return v.c[0] + 3 * v.c[1] + 5 * v.c[2] + 7 * v.c[3] + 11 * v.b[0] + 13 * v.b[1] + 17 * v.b[2] + 19 * v.b[3] +
         23 * v.h[0] + 29 * v.h[1] + 31 * v.uh[0] + 37 * v.uh[1];
}

/* the store cuts the value; so does reading it back */
struct s { signed char a; unsigned char b; short c; unsigned short d; };
NI int cut(int x, int y)
{
  struct s s;
  s.a = x + y; s.b = x + y; s.c = x * y; s.d = x * y;
  return s.a + 3 * s.b + 5 * s.c + 7 * s.d;
}
NI int cut_want(int x, int y)
{
  volatile struct s s;
  s.a = x + y; s.b = x + y; s.c = x * y; s.d = x * y;
  return s.a + 3 * s.b + 5 * s.c + 7 * s.d;
}

/* a narrow store over the word, before and after the read */
NI unsigned over(unsigned x, unsigned y)
{
  union u v;
  v.w = x;
  unsigned before = v.b[1];
  v.b[1] = y;
  return before * 1000 + v.b[1] + v.b[2] * 7 + (v.uh[0] >> 8);
}

/* a read across the end of the stored value */
NI unsigned across(unsigned x, unsigned y)
{
  struct { unsigned a, b; } t = {x, y};
  unsigned short h;
  __builtin_memcpy(&h, (char *)&t + 3, 2);
  return h;
}

/* the neighbour's address escapes, also one past its end */
NI void fill(int *p, int n) { while (n--) *--p = n; }
NI int neighbour(int x, int y)
{
  int t[4], keep[2];
  keep[0] = x; keep[1] = y;
  fill(t + 4, 4);
  return keep[0] * 100 + keep[1] * 10 + t[3];
}

int main(void)
{
  static const unsigned v[] = {0, 1, 0x7f, 0x80, 0xff, 0x8000, 0x7fff, 0x12345678, 0x80808080, 0xfedcba98, 0xffffffff};
  int bad = 0;
  for (unsigned i = 0; i < sizeof v / sizeof *v; i++)
  {
    bad += all(v[i]) != all_want(v[i]);
    for (unsigned j = 0; j < sizeof v / sizeof *v; j++)
      bad += cut(v[i] & 0xffff, v[j] & 0x7fff) != cut_want(v[i] & 0xffff, v[j] & 0x7fff);
  }
  printf("bad %d\n", bad);
  printf("%u %u\n", over(0x11223344, 0x155), over(0xffffffff, 0));
  printf("%x\n", across(0xaa000000, 0xbb));
  printf("%d\n", neighbour(4, 5));
  return 0;
}
