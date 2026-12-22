#include <stdio.h>
#define P ((unsigned *)0x20001000)

#ifdef __TINYC__
__attribute__((noinline)) void wr(int n)
{
  unsigned *a = P;
  int i = 0;
  while (i < n) { a = P + 1; i = i + 1; }
  *a = 99;
}

/* Load through the phi: a dereferenced src1, which dl_subst_uses
 * likewise cannot rewrite. */
__attribute__((noinline)) unsigned rd(int n)
{
  unsigned *a = P;
  int i = 0;
  while (i < n) { a = P + 1; i = i + 1; }
  return *a;
}

/* Neighbouring value use: the phi is read as a value, not as an address,
 * so the guarded rewrite to a SELECT is correct here. */
__attribute__((noinline)) unsigned off(int n)
{
  unsigned *a = P;
  int i = 0;
  while (i < n) { a = P + 1; i = i + 1; }
  return (unsigned)(a - P);
}
#endif

int main(void)
{
#ifdef __TINYC__
  P[0] = P[1] = 0;
  wr(2);
  printf("%u %u\n", P[0], P[1]);
  P[0] = P[1] = 0;
  wr(0);
  printf("%u %u\n", P[0], P[1]);
  printf("%u %u\n", off(2), off(0));
  P[0] = 7; P[1] = 8;
  printf("%u %u\n", rd(2), rd(0));
#else
  printf("0 99\n");
  printf("99 0\n");
  printf("1 0\n");
  printf("8 7\n");
#endif
  return 0;
}
