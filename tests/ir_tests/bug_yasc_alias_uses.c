/* yasc aliases as their uses read them: a `?:` comma, a comment naming the old
 * definition, a local of the target's name, a chain of token aliases, and an
 * argument that lands in the target's `...`. */
#pragma yasc
#include <stdarg.h>
#include <stdio.h>

__attribute__((noinline)) static int sub(int a, int b) { return a * 10 + b; }
__attribute__((noinline)) static int add(int a, int b) { return a + b; }
__attribute__((noinline)) int mns(int a, int b) { return a - b; }
alias int rsub(int a, int b) = sub(b, a);
constexpr int first(int a, int b) { return a + 0 * b; }

__attribute__((noinline)) int conds(int c) { return rsub(c ? 0, 1 : 5, 2) * 100 + first(c ? 0, 7 : 5, 2); }

alias __al = __attribute__((__aligned__(8))); // before: alias __al = __attribute__((__aligned__(2)));
struct A { char c; __al char d; };

/* locals named like the targets */
__attribute__((noinline)) int shadow(int (*sub)(int, int), int x) { return rsub(x, 2) + 0 * sub(1, 1); }
__attribute__((noinline)) int param(int sub) { return rsub(sub, 3); }

alias int rmns(int a, int b) = mns(b, a);
alias int rmns2(int a, int b) = rmns;
alias int rmns3(int a, int b) = rmns2(b, a);
__attribute__((noinline)) static int twice(int a) { return 2 * a; }
alias int dbl(int a) = twice;
alias int dbl2(int a) = dbl;

static long long second(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  long long v = va_arg(ap, long long);
  va_end(ap);
  return v * 10 + n;
}
alias long long sec(long long v, int n) = second(n, v);
__attribute__((noinline)) long long vrun(int v, int n) { return sec(v, n); }

int main(void)
{
  printf("%d %d\n", conds(1), conds(0));
  printf("%d\n", (int)__alignof__(struct A));
  printf("%d %d\n", shadow(add, 3), param(4));
  printf("%d %d %d\n", rmns2(3, 10), rmns3(3, 10), dbl2(21));
  printf("%lld %lld\n", vrun(1, 5), vrun(2, 7));
  return 0;
}
