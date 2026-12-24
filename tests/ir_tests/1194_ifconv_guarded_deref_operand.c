/* `p ? p->n & 1 : 0`: copy propagation leaves the dereference as an operand of
 * the AND, and if-conversion ran that AND before the select.  The read of NULL
 * faulted on YasOS (the native tcc, in xs_mark). */
#include <stdio.h>

typedef struct { int n; int pad[4]; } X;

/* An unmapped address that only a guard keeps from being read. */
#define BAD ((X *)0xE8000000u)

__attribute__((noinline)) static int f_and(X *x) { return x != BAD ? x->n & 1 : 0; }
__attribute__((noinline)) static int f_add(X *x, int k) { return x != BAD ? x->n + k : 7; }
__attribute__((noinline)) static int f_sub(X *x, int k) { return x != BAD ? k - x->n : 9; }
__attribute__((noinline)) static int f_abs(int v) { return v < 0 ? -v : v; }

int main(void)
{
  X x = {5, {0}};
  printf("%d %d %d\n", f_and(&x), f_add(&x, 10), f_sub(&x, 100));
  printf("%d %d\n", f_abs(-3), f_abs(4));
  printf("%d %d %d\n", f_and(BAD), f_add(BAD, 10), f_sub(BAD, 100));
  return 0;
}
