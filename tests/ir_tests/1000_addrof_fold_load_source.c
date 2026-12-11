/* param_addrof_const_fold's acf_look_through took the source of a LOAD def of
 * the stored temp as the constant being stored, without testing is_lval: for
 * `*(int *)&x = g;` it rewrote every later read of x with the lval `g` and
 * cleared is_lval, so f returned the address of g instead of its value
 * (docs/bugs/addrof-fold-load-source-taken-as-address.md). */
#include <stdio.h>

#define N __attribute__((noinline))

int g = 4;
int arr[2] = { 10, 20 };

/* The report's reproducer: store the global's value through &x, return x.
 * f(1) must be 4, not the address of g. */
N int f(int x) { *(int *)&x = g; return x; }

/* The same shape with an array element: store arr[1]'s value through &x.
 * fa(0) must be 20. */
N int fa(int x) { *(int *)&x = arr[1]; return x; }

/* The pass's intended case: a constant stored through &x must still fold,
 * so f2(1) is 7. */
N int f2(int x) { *(int *)&x = 7; return x; }

/* The local analogue of the reproducer: store g into a local through &y.
 * fl(1) must be 4. */
N int fl(int x) { int y = 0; *(int *)&y = g; return y; }

int main(void)
{
  printf("f %d\n", f(1));
  printf("fa %d\n", fa(0));
  printf("f2 %d\n", f2(1));
  printf("fl %d\n", fl(1));
  return 0;
}