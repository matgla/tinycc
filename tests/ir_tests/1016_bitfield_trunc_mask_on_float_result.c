#include <stdio.h>

/* docs/bugs/bitfield-trunc-mask-on-float-result.md:
   a wide unsigned bit-field used in float arithmetic must not have the
   floating result masked with (1 << field width) - 1, and a bit-precise
   (_BitInt) bit-field must not be truncated to its field width either. */

struct B { unsigned long long a:40; };

__attribute__((noinline)) double f1(unsigned long long v, double d) { struct B s; s.a = v; return s.a + d; }
__attribute__((noinline)) double f2(unsigned long long v, double d) { struct B s; s.a = v; return d + s.a; }
__attribute__((noinline)) double f3(unsigned long long v, double d) { struct B s; s.a = v; return s.a * d; }
__attribute__((noinline)) double f4(unsigned long long v, double d) { struct B s; s.a = v; return s.a / d; }

/* the 40-bit field width must still govern pure integer arithmetic */
__attribute__((noinline)) unsigned long long g1(unsigned long long v) { struct B s; s.a = v; return s.a + s.a; }
__attribute__((noinline)) unsigned long long g2(unsigned long long v, unsigned long long y) { struct B s; s.a = v; return s.a + y; }

struct S { unsigned _BitInt(40) f : 36; };
__attribute__((noinline)) void h(struct S *s, unsigned _BitInt(40) y){
  unsigned _BitInt(40) a = s->f + s->f;
  unsigned _BitInt(40) b = s->f + y;
  unsigned _BitInt(40) c = s->f << 3;
  printf("%llx\n", (unsigned long long)a);
  printf("%llx\n", (unsigned long long)b);
  printf("%llx\n", (unsigned long long)c);
}

int main(void) {
  printf("%f\n", f1(0x12345678ULL, 1.5));
  printf("%f\n", f2(0x12345678ULL, 1.5));
  printf("%f\n", f3(0x12345678ULL, 1.5));
  printf("%f\n", f4(0x12345678ULL, 1.5));
  printf("%llx\n", g1(0xFFFFFFFFFFULL));
  printf("%llx\n", g2(0xFFFFFFFFFFULL, 1ULL));
  struct S s; s.f = 0xfffffffffULL;
  h(&s, 5);
  return 0;
}