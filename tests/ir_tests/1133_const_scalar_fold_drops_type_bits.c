#include <stdio.h>

const signed char sc = 1;
const unsigned char uc = 200;
const unsigned _BitInt(8) u = 200;
const unsigned _BitInt(40) w = 0xffffffffffuwb;
const _BitInt(5) s5 = -1;
const long long ll = -123456789LL;
const unsigned long ul = 4000000000UL;
const double d = 2.5;
const int al __attribute__((aligned(16))) = 3;

int main(void)
{
  printf("gen %d %d\n",
         _Generic(sc, signed char: 1, char: 2, unsigned char: 3, default: 4),
         _Generic(uc, signed char: 1, char: 2, unsigned char: 3, default: 4));
  printf("val %d %d\n", (int)sc, (int)uc);
  printf("bit8 %d %d %d\n",
         _Generic(u, unsigned _BitInt(8): 1, unsigned char: 2, default: 3),
         (int)sizeof(u + u), (int)(u + u));
  printf("bit40 %d %d %d\n",
         _Generic(w, unsigned _BitInt(40): 1, unsigned long long: 2, default: 3),
         (int)(w + 1uwb == 0), (int)sizeof(w));
  printf("bit5 %d %d\n", (int)s5,
         _Generic(s5, _BitInt(5): 1, signed char: 2, default: 3));
  __auto_type b = sc;
  __auto_type bu = u;
  printf("auto %d %d %d %d\n",
         _Generic(b, signed char: 1, default: 4),
         _Generic(&b, signed char *: 1, default: 4),
         _Generic(bu, unsigned _BitInt(8): 1, unsigned char: 2, default: 3),
         _Generic(&bu, unsigned _BitInt(8) *: 1, default: 4));
  printf("typeof %d %d\n",
         _Generic((__typeof__(sc) *)0, const signed char *: 1, signed char *: 2, default: 3),
         _Generic((__typeof__(u) *)0, const unsigned _BitInt(8) *: 1, unsigned _BitInt(8) *: 2, default: 3));
  printf("align %d\n", (int)__alignof__(al));
  printf("plain %lld %lu %d\n", ll, ul, (int)d);
  return 0;
}
