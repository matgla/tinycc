#include <stdio.h>
#include <stdint.h>

struct S { int p, q; };
struct S g_and[4];
struct S g_or[4];
struct S g_xor[4];
struct S g_subtainted[4];
struct S g_subint[4];
struct S g_rev[4];
int g_idx[4];

/* Integer derived from the VLA address by AND, then added to a global
 * address: the result points into the global, not into the VLA. */
__attribute__((noinline)) void f_and(int n)
{
  signed char a[n];
  signed char *b = (signed char *)g_and;
  *(int *)(b + ((uintptr_t)a & 3) + 4) = 5;
}

/* Same integer, through OR. */
__attribute__((noinline)) void f_or(int n)
{
  signed char a[n];
  *(int *)((signed char *)g_or + (((uintptr_t)a & 3) | 1) + 3) = 6;
}

/* Same integer, through XOR. */
__attribute__((noinline)) void f_xor(int n)
{
  signed char a[n];
  *(int *)((signed char *)g_xor + (((uintptr_t)a & 3) ^ 1) + 3) = 7;
}

/* Difference of two VLA addresses is an integer (here 0), not a pointer
 * into the VLA. */
__attribute__((noinline)) void f_subtainted(int n)
{
  signed char a[n];
  *(int *)((signed char *)g_subtainted + 4 + ((uintptr_t)a - (uintptr_t)a)) = 8;
}

/* Integer from AND, through SUB. */
__attribute__((noinline)) void f_subint(int n)
{
  signed char a[n];
  *(int *)((signed char *)g_subint + (((uintptr_t)a & 3) - 1) + 5) = 9;
}

/* Integer first, global address last: order of the ADD operands. */
__attribute__((noinline)) void f_rev(int n)
{
  signed char a[n];
  *(int *)(((uintptr_t)a & 3) + 4 + (signed char *)g_rev) = 10;
}

/* A store through the VLA itself must stay live. */
__attribute__((noinline)) int f_live(int n)
{
  signed char a[n];
  *(int *)a = 11;
  return *(int *)a;
}

/* A dead VLA next to a global store indexed by an ordinary parameter. */
__attribute__((noinline)) void f_idx(int n, int i)
{
  signed char a[n];
  g_idx[i] = 12;
}

int main(void)
{
  f_and(4);
  printf("%d\n", g_and[0].q);
  f_or(4);
  printf("%d\n", g_or[0].q);
  f_xor(4);
  printf("%d\n", g_xor[0].q);
  f_subtainted(4);
  printf("%d\n", g_subtainted[0].q);
  f_subint(4);
  printf("%d\n", g_subint[0].q);
  f_rev(4);
  printf("%d\n", g_rev[0].q);
  printf("%d\n", f_live(4));
  f_idx(4, 1);
  printf("%d\n", g_idx[1]);
  return 0;
}
