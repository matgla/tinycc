/* Branch chains over one pair of floating-point operands: what the first
 * branches leave decides later ones (x86_64 folds `x==y && x!=y`,
 * `isunordered(x,y) || x>=y || x<y`, fabs(x) < 0), and a NaN must still take
 * the unordered answer of every relation in either operand order. */
#include <stdio.h>
#include <math.h>

#define F(T, n, e) __attribute__((noinline)) static int n(T x, T y) { if (e) return 1; return 0; }
F(float, a1, (x == y) && (x != y))
F(float, a2, (x < y) && (x > y))
F(float, a3, (x < y) && (y < x))
F(float, a4, (x == y) || (x != y))
F(float, a5, __builtin_isunordered(x, y) || (x >= y) || (x < y))
F(float, a6, __builtin_isunordered(y, x) || (x <= y) || (y < x))
F(double, b1, !(x < y) && !(y <= x))
F(double, b2, (x <= y) && (y <= x) && (x != y))
F(double, b3, !__builtin_isunordered(x, y) && !(x < y) && !(x > y))
F(double, b4, (x >= y) || (y > x))
F(double, b5, (x < y) || (x == y) || (x > y))
F(double, b6, !(x <= y) && (y >= x))
F(double, b7, fabs(x) < 0.0 || 0.0 <= fabs(y))
F(double, b8, fabs(x) >= 0.0 && !(0.0 > fabs(y)))

int main(void)
{
  double v[] = {NAN, 0.0, -0.0, 1.0, 2.0};
  for (int i = 0; i < 5; i++)
  {
    for (int j = 0; j < 5; j++)
    {
      float x = (float)v[i], y = (float)v[j];
      printf("%d%d%d%d%d%d%d%d%d%d%d%d%d%d ", a1(x, y), a2(x, y), a3(x, y), a4(x, y), a5(x, y), a6(x, y),
             b1(v[i], v[j]), b2(v[i], v[j]), b3(v[i], v[j]), b4(v[i], v[j]), b5(v[i], v[j]), b6(v[i], v[j]),
             b7(v[i], v[j]), b8(v[i], v[j]));
    }
    printf("\n");
  }
  return 0;
}
