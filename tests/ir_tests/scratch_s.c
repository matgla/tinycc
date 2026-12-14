#include <stdio.h>
struct G { int a, b; } gs = { 1, 2 };
static int ss[2];
__attribute__((noinline)) int g1(int x)
{
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(gs.a));
  return r;
}
__attribute__((noinline)) int g2(int x)
{
  ss[1] = x;
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(ss[1]));
  return r;
}
int main(void){ printf("%d %d\n", g1(0), g2(7)); return 0; }
