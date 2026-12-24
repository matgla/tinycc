/* yasc: default arguments of a function returning a function pointer, a
 * parameter bound that is a constant, `?:` of errors, a packed zeroing, and a
 * [:0] store whose right side indexes another [:0] slice */
#pragma yasc
#pragma comment(option, "-Wlifetime")
#include <stdio.h>

__attribute__((noinline)) int t(int x) { return x + 1; }
int (*f(int a, int b = 1))(int);
int (*f(int a, int b))(int) { return t; }

enum { N = 3 };
int sum(int *view a[N], int k) { return k + *a[0]; }

error E { A = 2, B = 3 };
static __attribute__((noinline)) !int pick(int c, error E a, error E b) { return c ? a : b; }

struct __attribute__((packed)) S { int *p; char n; };
int g = 7;
__attribute__((noinline)) static void packed(void)
{
  struct S s = { &g, 0 };
  @discard(printf("%d %d\n", *s.p, s.n));
}

int main(void)
{
  @discard(printf("%d\n", f(5)(1)));
  int one = 1;
  int *a[3] = { &one, &one, &one };
  @discard(printf("%d\n", sum(a, 4)));
  for (int c = 1; c >= 0; c--)
  {
    !int r = pick(c, error.A, error.B);
    int bad = 0;
    int v = r catch |e| (bad = 1, cast<as(int)>(e));
    @discard(printf("%d %d\n", bad, v));
  }
  packed();
  return 0;
}
