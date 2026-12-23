/* A struct passed by value through a pointer variable: SSA renaming of the
 * pointer dropped the operand's struct type, so the call took the size of the
 * unit's first struct (Args, 48 bytes) and misplaced every later argument. */
#include <stdio.h>

typedef struct { int a, b, c, d; } Op;
typedef struct { Op x, y, z; } Args;

__attribute__((noinline)) static void mk(Args *p, int k)
{
  int *w = (int *)p;
  for (int i = 0; i < 12; i++)
    w[i] = k + i;
}

__attribute__((noinline)) static void take(Op a, int s, Op b, int t)
{
  printf("%d %d %d %d | %d | %d %d %d %d | %d\n", a.a, a.b, a.c, a.d, s, b.a, b.b, b.c, b.d, t);
}

__attribute__((noinline)) static void f(int v)
{
  Args b;
  mk(&b, 1);
  Op *acc = NULL;
  if (b.x.a == v)
    acc = &b.y;
  else if (b.y.a == v)
    acc = &b.z;
  if (acc && acc->b)
    take(*acc, 77, *acc, 88);
  else
    printf("none\n");
}

int main(void)
{
  f(1);
  f(5);
  f(9);
  return 0;
}
