/* docs/bugs/pca-sret-copy-at-jump-target.md: a struct-returning call fills s,
 * the copy t = s follows, but a loop re-runs the copy without the call. */
#include <stdio.h>

struct S { int a, b, c, d; };

__attribute__((noinline)) struct S f(int k)
{
  struct S r;
  r.a = k * 2 + 1;
  r.b = k + 5;
  r.c = k;
  r.d = k + 3;
  return r;
}

__attribute__((noinline)) int g(int k, int cnt)
{
  struct S s, t;
  int n = 0, r = 0;
  s = f(k);
  do
  {
    t = s;
    t.a += 10;
    r += t.a + t.b + t.c + t.d;
    n++;
  } while (n < cnt);
  return r;
}

/* The same pattern with a backward goto: the copy is the loop body head. */
__attribute__((noinline)) int h(int k, int cnt)
{
  struct S s, t;
  int n = 0, r = 0;
  s = f(k);
loop:
  t = s;
  t.a += 10;
  r += t.a + t.b + t.c + t.d;
  n++;
  if (n < cnt)
    goto loop;
  return r;
}

/* The shape that stays correct and must keep working: the call that fills the
 * buffer runs again every iteration, right before the copy. */
__attribute__((noinline)) int p(int k, int cnt)
{
  struct S s, t;
  int r = 0;
  for (int n = 0; n < cnt; n++)
  {
    s = f(k + n);
    t = s;
    t.a += 10;
    r += t.a + t.b + t.c + t.d;
  }
  return r;
}

int main(void)
{
  printf("%d %d\n", g(3, 1), g(4, 3));
  printf("%d %d\n", h(3, 1), h(4, 3));
  printf("%d\n", p(3, 3));
  return 0;
}