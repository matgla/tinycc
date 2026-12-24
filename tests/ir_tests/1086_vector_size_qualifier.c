#include <stdio.h>

typedef int v4 __attribute__((vector_size(16)));
typedef volatile int v4v __attribute__((vector_size(16)));
typedef const int v4c __attribute__((vector_size(16)));

int main(void)
{
  volatile int __attribute__((vector_size(16))) v = {1, 2, 3, 4};
  const int __attribute__((vector_size(16))) c = {1, 2, 3, 4};
  int __attribute__((vector_size(16))) p = {1, 2, 3, 4};
  const volatile int __attribute__((vector_size(16))) cv = {1, 2, 3, 4};
  volatile int w __attribute__((vector_size(16))) = {1, 2, 3, 4};
  const int cw __attribute__((vector_size(16))) = {1, 2, 3, 4};
  v4v tv = {1, 2, 3, 4};
  v4c tc = {1, 2, 3, 4};
  volatile v4 qv = {1, 2, 3, 4};
  printf("v=%d c=%d p=%d cv=%d w=%d cw=%d tv=%d tc=%d qv=%d\n",
    _Generic(&v, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&c, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&p, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&cv, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&w, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&cw, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&tv, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&tc, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9),
    _Generic(&qv, volatile v4 *: 1, const v4 *: 2, const volatile v4 *: 3, v4 *: 4, default: 9));
  printf("elems=%d %d %d %d %d %d %d %d %d\n", v[0], c[1], p[2], cv[3], w[0], cw[1], tv[2], tc[3], qv[0]);
  return 0;
}
