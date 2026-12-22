#include <stdio.h>
static void get(unsigned *o, unsigned *m, int c) { if (c) *o = m[0]; else *o = m[1]; }
__attribute__((noinline)) void use(unsigned x) { printf("%u\n", x); }
unsigned g;
__attribute__((noinline)) void f(unsigned *m, int c, unsigned k)
{
  unsigned v, w;
  get(&v, m, c);
  get(&w, m, c);
  g = v + k;
  use(w);
}
__attribute__((noinline)) unsigned f_ret(unsigned *m, int c)
{
  unsigned v, w;
  get(&v, m, c);
  get(&w, m, c);
  (void)v;
  return w;
}
__attribute__((noinline)) void f_add(unsigned *m, int c, unsigned k)
{
  unsigned v, w;
  get(&v, m, c);
  get(&w, m, c);
  g = w + k;
  (void)v;
}
int main(void)
{
  unsigned a[2] = {11, 22};
  f(a, 0, 100);
  f(a, 1, 200);
  printf("%u\n", g);
  printf("%u\n", f_ret(a, 0));
  printf("%u\n", f_ret(a, 1));
  f_add(a, 1, 1000);
  printf("%u\n", g);
  return 0;
}
