/* Structs aligned past 8 on the stack (caller side), see al.c. */
#include <stdio.h>
struct __attribute__((aligned(32))) A32 { double a, b, c, d; };
struct __attribute__((aligned(16))) A16 { long long a, b, c; };
double al_plain(int, struct A32, double, struct A16, int);
double al_after_regs(double, double, double, double, double, double, double, double, double, struct A32);
struct A32 al_va(int, ...);
#define P(z) printf("%g %g %g %g\n", (z).a, (z).b, (z).c, (z).d)
int main(void)
{
  struct A32 x = {1, 2, 3, 4};
  struct A16 y = {5, 6, 7};
  printf("%.0f\n", al_plain(1, x, 2, y, 3));
  printf("%.0f\n", al_after_regs(1, 2, 3, 4, 5, 6, 7, 8, 9, x));
  P(al_va(0, x));
  P(al_va(1, 0.5, x));
  P(al_va(2, 0.5, 0.5, x));
  P(al_va(7, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, x));
  P(al_va(8, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, x));
  P(al_va(9, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, x));
  return 0;
}
