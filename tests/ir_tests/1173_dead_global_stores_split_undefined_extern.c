#include <stdio.h>

/* Two block-scope `extern int g;` name one object, but while g has no
 * ELF symbol yet each declaration is a Sym of its own.  A store through
 * one must not be treated as dead by a later store through another. */

__attribute__((noinline)) int f(int x, ...)
{
  extern int g;
  int t;
  g = x;
  { extern int g; t = g; }
  g = 7;
  return t;
}

__attribute__((noinline)) int p(int x)
{
  extern int g;
  int t;
  g = x;
  { extern int g; t = g; }
  g = 7;
  return t;
}

__attribute__((noinline)) int three(int x, ...)
{
  extern int g;
  int t;
  g = x;
  { extern int g; t = g; }
  { extern int g; g = t + 10; }
  { extern int g; t = g; }
  g = 7;
  return t;
}

/* A static local g hides the global; a block-scope `extern int g;`
 * inside the same function still names the global. */
__attribute__((noinline)) int shadow(int x)
{
  static int g;
  int t;
  g = x + 100;
  { extern int g; t = g; g = x; }
  return t;
}

extern int h;

__attribute__((noinline)) int fh(int x, ...)
{
  extern int h;
  int t;
  h = x;
  { extern int h; t = h; }
  h = 7;
  return t;
}

int g = 3;
int h = 3;

__attribute__((noinline)) int q(int x)
{
  extern int g;
  int t;
  g = x;
  { extern int g; t = g; }
  g = 7;
  return t;
}

int main(void)
{
  int r;
  r = f(5);
  printf("%d %d\n", r, g);
  r = p(9);
  printf("%d %d\n", r, g);
  r = three(20);
  printf("%d %d\n", r, g);
  r = shadow(5);
  printf("%d %d\n", r, g);
  r = shadow(6);
  printf("%d %d\n", r, g);
  r = q(11);
  printf("%d %d\n", r, g);
  r = fh(13);
  printf("%d %d\n", r, h);
  return 0;
}
