#include <stdio.h>
typedef int A3[3];
const __typeof__(int[3]) g = {1, 2, 3};

int main(void)
{
  const __typeof__(int[3]) x = {1, 2, 3};
  const A3 y = {1, 2, 3};
  __typeof__(int[3]) const z = {1, 2, 3};
  volatile __typeof__(int[3]) v = {1, 2, 3};
  const volatile __typeof__(int[3]) cv = {1, 2, 3};
  const __typeof__(int[2][3]) m = {{1, 2, 3}, {4, 5, 6}};
  __typeof__(const int[3]) w = {1, 2, 3};
  const __typeof__(int) s = 42;
  const __typeof__(int *) p = 0;
  const __typeof__(int *[3]) q = {0, 0, 0};
  printf("%d %d %d %d %d %d %d %d %d %d\n",
         _Generic(&x[0], const int *: 1, int *: 2),
         _Generic(&y[0], const int *: 1, int *: 2),
         _Generic(&z[0], const int *: 1, int *: 2),
         _Generic(&v[0], volatile int *: 1, int *: 2),
         _Generic(&cv[0], const volatile int *: 1, int *: 2),
         _Generic(&m[0][0], const int *: 1, int *: 2),
         _Generic(&w[0], const int *: 1, int *: 2),
         _Generic(s, const int: 1, int: 2),
         _Generic(p, const int *: 1, int *: 2),
         _Generic(&q[0], int * const *: 1, int **: 2));
  printf("%d\n", _Generic(&g[0], const int *: 1, int *: 2));
  return 0;
}
