/*
 *  TCC Tests - a `return` reads its value before __attribute__((cleanup)) runs
 *
 *  C (gcc, clang) evaluates the return operand before the cleanup functions
 *  run.  tcc left the operand as an lvalue, ran the cleanups in leave_scope
 *  and only then read it for RETURNVALUE, so a cleanup that wrote the
 *  returned variable itself, or a global the return read, changed the
 *  returned value -- at every -O level, and in inline expansions too.
 *  docs/bugs/cleanup-attribute-runs-before-return-value-is-read.md
 */
#include <stdio.h>

struct S
{
  int a[2];
};

static int g = 5;

/* the cleanup writes the returned variable itself and a global the return reads */
static void clr(int *p)
{
  g = 0;
  p[0] = 0;
  p[1] = 0;
}

/* the struct variant of clr */
static void clrs(struct S *p)
{
  g = 0;
  p->a[0] = 0;
  p->a[1] = 0;
}

/* a cleanup that touches nothing the return reads: the value must pass through */
static int touched;
static void clr_touch(int *p)
{
  touched += *p;
}

/* return reads a global the cleanup zeroes */
__attribute__((noinline)) int f(int v)
{
  __attribute__((cleanup(clr))) int x = v;
  return g;
}

/* return reads the cleaned variable itself */
__attribute__((noinline)) int h(int v)
{
  __attribute__((cleanup(clr))) int x = v;
  return x;
}

/* the returned value is unrelated to the cleaned variable */
__attribute__((noinline)) int unrelated(int v, int w)
{
  __attribute__((cleanup(clr_touch))) int x = v;
  return w;
}

/* a struct returned by value: the copy to the return slot must happen
 * before the cleanup zeroes it */
__attribute__((noinline)) struct S fs(int v)
{
  struct S s __attribute__((cleanup(clrs)));
  s.a[0] = v;
  s.a[1] = v + 1;
  return s;
}

/* inline expansions (scalar and struct return) are wrong the same way */
static inline int fi(int v)
{
  __attribute__((cleanup(clr))) int x = v;
  return x;
}

static inline struct S fsi(int v)
{
  struct S s __attribute__((cleanup(clrs)));
  s.a[0] = v;
  s.a[1] = v + 1;
  return s;
}

int main(void)
{
  int a = f(3);
  printf("%d\n", a);
  g = 7;
  int b = h(g);
  printf("%d\n", b);
  printf("%d\n", unrelated(3, 42));
  g = 9;
  struct S s = fs(10);
  printf("%d %d\n", s.a[0], s.a[1]);
  g = 11;
  printf("%d\n", fi(g));
  g = 13;
  struct S t = fsi(14);
  printf("%d %d\n", t.a[0], t.a[1]);
  return 0;
}
