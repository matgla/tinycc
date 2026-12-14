/* Inline asm on the x87 stack (caller side), see x87asm.c. */
#include <stdio.h>
long double x_atan2(long double, long double);
double x_sqrt(double);
float x_sqrtf(float);
double x_store(long double);
double x_pop(long double);
long double x_swap(long double, long double, long double *);
long double x_scale(long double, int);
int main(void)
{
  long double o;
  printf("%.18Lg\n", x_atan2(1.0L, 1.0L));
  printf("%.17g %.9g\n", x_sqrt(2.0), (double)x_sqrtf(9.0f));
  for (int i = 0; i < 12; i++) /* a leaked x87 slot shows up past 8 */
    printf("%.17g %.17g ", x_store(i + 0.5L), x_pop(i * 2.0L));
  printf("\n%.18Lg ", x_swap(1.5L, 2.5L, &o));
  printf("%.18Lg\n", o);
  printf("%.18Lg\n", x_scale(1.25L, 10));
  return 0;
}
