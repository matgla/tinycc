#include <stdio.h>
__attribute__((noinline)) int f(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(p.a));
  return r;
}
int main(void) { printf("%d\n", f(3, 4)); return 0; }
