#include <stdio.h>
double named_mix(int a, double x, long b, double y, ...);
long many(long a, long b, long c, long d, long e, long f, long g, ...);
int via_param(int n, ...);
int main(void) {
  printf("%g\n", named_mix(1, 0.5, 2, 0.25, 9, 1.0, 1, 2.0, 2, 3.0, 3, 4.0, 4, 5.0, 5, 6.0, 6, 7.0, 7, 8.0, 8, 9.0, 9));
  printf("%ld\n", many(1, 2, 3, 4, 5, 6, 7, 8L, 9L, 10L, 0L));
  printf("%d\n", via_param(3, 4, 5, 6));
  return 0;
}
