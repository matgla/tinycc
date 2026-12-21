/* ra:reload_elim drops a reload at a label that only `goto *p` reaches. */
#include <stdio.h>
typedef union { double d; unsigned long long u; } U;
__attribute__((noinline)) unsigned long long f(double a, double b, int k, int j){
  static void *tab[2] = {&&L, &&Z};
  U x;
  if (k) { x.d = b; goto *tab[j & 1]; }
  x.d = a;
 L: return x.u;
 Z: return 99;
}
int main(void){ printf("%llx %llx\n", f(1.5, 2.5, 0, 0), f(1.5, 2.5, 1, 0)); return 0; }
