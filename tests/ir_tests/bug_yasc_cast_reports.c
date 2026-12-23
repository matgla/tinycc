/* yasc cast<>: what the reports of the third batch asked to run */
#pragma yasc
#include <stdio.h>
#include <stdint.h>
#include <string.h>

struct b8 { unsigned char b[8]; };
struct u2 { unsigned char pad; struct b8 v; } __attribute__((packed));
static struct u2 g;
__attribute__((noinline)) uint64_t rd2(struct b8 *p) { return cast<bits(uint64_t)>(*p); }

struct S { unsigned a : 3; unsigned b : 29; };
__attribute__((noinline)) static void dirty(void)
{
  volatile unsigned x[32];
  for (int i = 0; i < 32; i++)
    x[i] = 0xffffffffu;
}
__attribute__((noinline)) static unsigned bfu(struct S s) { return cast<bits(unsigned)>(s.a); }
__attribute__((noinline)) static int bfi(struct S s) { return cast<bits(int)>(s.a); }

struct A { char tag; _Alignas(8) char buf[16]; };
static struct A ga;
static __attribute__((noinline)) int member_align(void)
{
  ga.buf[0] = 7;
  uint64_t *p = cast<ptr(uint64_t *)>(ga.buf);
  return (int)(*p & 0xff);
}

struct __attribute__((packed)) P { char c; int x; };
static __attribute__((noinline)) int read_packed_x(struct P *pk)
{
  int *p = cast<align(4)>(&pk->x);
  return *p;
}

static int fn2(void) { return 7; }

__attribute__((noinline)) static int qual_array(void)
{
  static char buf[2][4] = { { 1, 2, 3, 4 } };
  char (*view a)[4] = buf;
  const char (*view c)[4] = cast<as(const char (*view)[4])>(a);
  return c[0][1];
}

__attribute__((noinline)) static int halves(_Float16 h, _Complex float cf)
{
  double d = cast<as(double)>(h);
  int i = cast<int(int)>(h);
  _Complex double cd = cast<as(_Complex double)>(cf);
  double re = cast<float(double)>(cf);
  return (int)(d * 10) * 1000 + i * 100 + (int)__imag__ cd * 10 + (int)re;
}

int main(void)
{
  uint64_t d = 1ull << 40;
  memcpy(g.v.b, &d, 8);
  @discard(printf("%d\n", (int)(rd2(&g.v) >> 40)));
  struct S s = { 5, 1234 };
  dirty();
  unsigned a = bfu(s);
  dirty();
  int b = bfi(s);
  @discard(printf("%u %d\n", a, b));
  @discard(printf("%d\n", member_align()));
  _Alignas(4) char raw[8] = { 0 };
  struct P *pk = cast<ptr(struct P *)>(raw + 3);
  pk->x = 77;
  @discard(printf("%d\n", read_packed_x(pk)));
  int (*fp2)(void) = cast<as(int (*)(void))>(fn2);
  @discard(printf("%d %d\n", fp2(), qual_array()));
  @discard(printf("%d\n", halves(2.5f16, 3.0f + 4.0if)));
  return 0;
}
