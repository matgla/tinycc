#include <stdio.h>
#define NI __attribute__((noinline))

/* two names of one object: an alias, an asm label */
int g1 = 3; extern int a1 __attribute__((alias("g1")));
NI int fwd(int x) { g1 = 1; a1 = x; return g1 + 1; }

int g2 = 7; extern int a2 __attribute__((alias("g2")));
NI int hoist(int k) { int a = g2; a2 = k; int b = g2; return a * 100 + b; }

int g3 = 7; extern int h3 __asm__("g3");
NI int loop(int n) { int s = 0, i = 0; do { s += g3; h3 = s; i++; } while (i < n); return s; }

int g4 = 3; extern int a4 __attribute__((alias("g4")));
NI int join(int c, int x) { int r = g4; if (c) a4 = x; return r * 100 + g4; }

int g5[4] = {1, 3, 5, 7}; extern int a5[4] __attribute__((alias("g5")));
NI int indexed(int c, int i, int x) { int r = g5[1]; if (c) a5[i] = x; return r * 100 + g5[1]; }

int target = 1;
static int t_alias __attribute__((alias("target")));
NI void set_alias(int v) { t_alias = v; }
NI int get_target(void) { return target; }

/* one object, two block-scope externs while it has no address yet */
NI int twice(int c, int x, ...)
{
  extern int later;
  int r = later;
  if (c) { extern int later; later = x; }
  return r * 100 + later;
}
int later = 3;

static int hidden = 7;
NI void set_hidden(int k) { extern int hidden; hidden = k; }
NI int get_hidden(void) { return hidden; }

int main(void)
{
  printf("%d %d %d %d %d\n", fwd(5), hoist(4), loop(3), join(1, 5), indexed(1, 1, 9));
  set_alias(42);
  set_hidden(4);
  printf("%d %d %d\n", get_target(), twice(1, 5), get_hidden());
  return 0;
}
