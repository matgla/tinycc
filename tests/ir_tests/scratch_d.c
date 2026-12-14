#include <stdio.h>
__attribute__((noinline)) int wm_nonconst(int x, int y)
{
  struct { int a, b; } p = { x, y };
  asm volatile("mov r0, %1\n\tstr r0, %0" : "=m"(p.b) : "r"(7) : "r0");
  return p.a + p.b;
}
__attribute__((noinline)) int wm_const(int x)
{
  struct { int a, b; } p = { 1, 2 };
  asm volatile("mov r0, %1\n\tstr r0, %0" : "=m"(p.b) : "r"(x) : "r0");
  return p.a + p.b;
}
__attribute__((noinline)) int wm_readonly(int x)
{
  struct { int a, b; } p = { 1, 2 };
  asm volatile("mov r0, %1\n\tstr r0, %0" : "=m"(p.b) : "r"(x) : "r0");
  return p.b;
}
int main(void){ printf("%d %d %d\n", wm_nonconst(3,4), wm_const(40), wm_readonly(40)); return 0; }
