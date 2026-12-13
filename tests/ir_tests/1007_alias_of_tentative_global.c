#include <stdio.h>
#define NI __attribute__((noinline))

/* The report's reproducer: an alias of a tentatively defined global, written
 * through the alias and read through the target. */
int g;
extern int a __attribute__((alias("g")));
NI void f(int x)
{
  a = x;
}

/* The other direction: written to the target, read through the alias. */
NI void wg(int x)
{
  g = x;
}

/* The alias is declared before the tentative definition. */
extern int h_alias __attribute__((alias("h")));
int h;
NI void hf(int x)
{
  h_alias = x;
}

/* A tentative definition that gets its initializer further down the file. */
int d;
extern int d_alias __attribute__((alias("d")));
int d = 7;

/* The same with a tentative array. */
int arr[4];
extern int arr_a[4] __attribute__((alias("arr")));
NI void wa(int i, int x)
{
  arr_a[i] = x;
}

/* Neighbouring cases the fix must keep: aliases of an already defined object,
   declared after and before the definition. */
static int init1 = 11;
extern int init1_alias __attribute__((alias("init1")));
extern int init2_alias __attribute__((alias("init2")));
static int init2 = 22;

int main(void)
{
  f(5);
  printf("%d %d\n", g, a);
  wg(9);
  printf("%d\n", a);
  hf(8);
  printf("%d %d\n", h, h_alias);
  printf("%d %d\n", d, d_alias);
  wa(2, 3);
  printf("%d %d\n", arr[2], arr_a[2]);
  printf("%d %d\n", init1, init1_alias);
  printf("%d %d\n", init2, init2_alias);
  return 0;
}
