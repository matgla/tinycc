/* ssa:deref_indexed must not move the load of a dereferenced operand up to the
 * ADD that forms its address past a direct write (x = v) to a local whose
 * address is taken: the write's destination is the plain VAR vreg (not an
 * lvalue, not a STACKOFF, and the opcode reads), so ir_range_safe does not see
 * it as a memory write, and when the pointer names x the consumer reads the
 * old value.  docs/bugs/deref-indexed-load-moves-above-local-write.md */
#include <stdio.h>

#define N __attribute__((noinline))

/* keep returns its argument through a static volatile pointer, so the compiler
 * cannot prove which local the pointer names. */
static int *keep(int *p)
{
  static int *volatile s;
  s = p;
  return s;
}

static int other[2] = {50, 60};

/* The report's reproducer: q names x when c != 0 (14 109; the bug gives 8). */
N int f(int *a, int i, int v, int c)
{
  int x = 1;
  int y = 100;
  int *p = c ? &x : &y;
  int *q = p + i;
  x = v;
  return v + *q;
}

/* Table rows: the write is v * 3 / v, the consumer adds / xors (28 / 0). */
N int g1(int *a, int i, int v, int c)
{
  int x = 1;
  int *p = c ? &x : a;
  int *q = p + i;
  x = v * 3;
  return v + *q;
}

N int g2(int *a, int i, int v, int c)
{
  int x = 1;
  int *p = c ? &x : a;
  int *q = p + i;
  x = v;
  return v ^ *q;
}

/* Register form: the address is a + b at run time (off = 0; 14). */
N int g3(int *a, int off, int v)
{
  int x = 1;
  char *p = (char *)keep(&x);
  int *q = (int *)(p + off);
  x = v;
  return v + *q;
}

/* Displacement form: the address is p + #-4 (14; the bug gives 8). */
N int a5(int v)
{
  int x = 1;
  int *p = keep(&x + 1);
  int *q = &p[-1];
  x = v;
  return v + *q;
}

int main(void)
{
  printf("%d %d\n", f(0, 0, 7, 1), f(0, 0, 9, 0));
  printf("%d\n", g1(other, 0, 7, 1));
  printf("%d\n", g2(other, 0, 7, 1));
  printf("%d\n", g3(0, 0, 7));
  printf("%d\n", a5(7));
  return 0;
}