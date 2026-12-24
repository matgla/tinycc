#include <stdio.h>
#include <stdlib.h>
__attribute__((noinline)) unsigned long long f(int n) {
  void *const p = malloc(n);
  unsigned long long r = 0;
  int i = 0;
L:
  r += __builtin_dynamic_object_size(p, 0);
  n = 100;
  if (++i < 3) goto L;
  free(p);
  return r;
}
int main(void) { printf("%llu\n", f(7)); return 0; }
