/* A char/short widened to long long keeps its sign in the high word: the
 * shifts below read bits 32..63, which come only from the sign (pr59747:
 * x86_64's ZEXT of a short-typed source let known_bits fold
 * ((long long)s >> 56) & 1 to 0).  Unsigned narrow values stay zero there. */
#include <stdio.h>

int a[6], c = 1;
short s;
signed char sc;
unsigned short us = 0xFFFF;
unsigned char uc = 0xFF;

__attribute__((noinline)) static int at(int p) { return a[p]; }

int main(void)
{
  a[1] = 7;
  if (c)
    s--, sc -= 3;
  long long fs = s, fc = sc, fus = us, fuc = uc;
  printf("%d %d\n", at((fs >> 56) & 1), at((fc >> 40) & 1));
  printf("%lld %lld\n", fs >> 33, fc >> 63);
  printf("%lld %lld\n", fus >> 15, fuc >> 7);
  printf("%llx %llx\n", (unsigned long long)fs >> 48, (unsigned long long)fc >> 32);
  printf("%d\n", (int)(((long long)s * 2) >> 60));
  return 0;
}
