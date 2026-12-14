/* A 64-bit compare of a zero-extended int whose range is known: decided only
 * where every value in the range agrees, against any 64-bit constant, signed
 * or unsigned (x86_64 VRP folds `(unsigned long)(unsigned)(v - 1) < UINT_MAX`
 * for v > 0, gcc torture 20041114-1). */
#include <stdio.h>

typedef unsigned long long u64;
typedef long long s64;
#define T(name, cond)                                                                                                  \
  __attribute__((noinline)) static int name(int v)                                                                     \
  {                                                                                                                    \
    if (v <= 0 || v > 1000)                                                                                            \
      return -1;                                                                                                       \
    u64 y = (unsigned)(v - 1);                                                                                         \
    s64 z = (unsigned)(v - 1);                                                                                         \
    return cond;                                                                                                       \
  }
T(a, y < 0xFFFFFFFFull)
T(b, y == 0xFFFFFFFFull)
T(c, z < -1ll)
T(d, z > -1ll)
T(e, y < 0x100000000ull)
T(f, y >= 999ull)
T(g, y > 0xFFFFFFFFFFFFFFFFull)
T(h, z <= 998ll)
T(i, y != 0x80000000ull)
T(j, z < -9223372036854775807ll + 5)
__attribute__((noinline)) static int k(unsigned x) { u64 y = x; return y < 0xFFFFFFFFull; }
__attribute__((noinline)) static int m(int x) { u64 y = (unsigned)x; return y > 0x7FFFFFFFull; }

int main(void)
{
  int vs[] = {1, 2, 500, 1000};
  for (int n = 0; n < 4; n++)
  {
    int v = vs[n];
    printf("%d%d%d%d%d%d%d%d%d%d\n", a(v), b(v), c(v), d(v), e(v), f(v), g(v), h(v), i(v), j(v));
  }
  printf("%d %d %d %d\n", k(0xFFFFFFFFu), k(7), m(-1), m(3));
  return 0;
}
