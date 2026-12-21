/* A computed goto to a label between a counter's init and its loop: the second
 * entry finds the counter where the first left it, so the init is no trip count,
 * no closed form and nothing to unroll by. */
#include <stdio.h>
int a[8], hits;
#define F(name, decl, init, loop, res) \
__attribute__((noinline)) int name(int n) { static void *tab[] = {&&again, &&done}; int s = 0; decl; init; \
again: hits++; loop; s++; if (s < n) goto *tab[0]; goto *tab[1]; done: return s * 1000 + (res); }
F(f1, int i; int r = 0, i = 0, for (; i < 4; i++) r += 3, r * 10 + i)
F(f2, int i; int r = 0, i = 0, do r += 3; while (++i < 4), r * 10 + i)
F(f3, int i, i = 0, for (; i < 10; i++) a[i & 7] = hits, a[3] * 10 + i)
F(f4, int i, i = 0, for (; i < 30; i++) a[i & 7] += hits, a[3] * 10 + i)
F(f5, int i; int r = 1, i = 0, for (; i < 5; i++) r = r * 3 + i, r + i)
F(f6, int i; int r = 1, i = 0, do { r = r * 3 + i; i++; } while (i < 5), r + i)
F(f7, int i, i = 0, for (; i < 100; i++) , i)
F(f8, int i, i = 0, do { i++; } while (i < 100) , i)
F(f9, int i, i = 0, do { a[i] = 7; i++; } while (i < 4) , i)
F(fa, int i, i = 0, while (1) { a[i & 7] += 5; if (i >= 3) break; i++; } , i + a[3])
int main(void)
{
  int (*t[])(int) = {f1, f2, f3, f4, f5, f6, f7, f8, f9, fa};
  for (int k = 0; k < 10; k++) { int x = t[k](1), y = t[k](3); printf("%x:%d %d %d\n", k, x, y, a[0] + a[5]); }
  return 0;
}
