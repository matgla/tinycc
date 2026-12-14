__attribute__((noinline)) int rw(int x, int y)
{
  struct { int a, b; } p = { x, y };
  asm volatile("ldr r0, %0\n\tadds r0, r0, #5\n\tstr r0, %0" : "+m"(p.a) : : "r0");
  return p.a + p.b;
}
__attribute__((noinline)) int wm(int x)
{
  struct { int a, b; } p = { 1, 2 };
  asm volatile("mov r0, %1\n\tstr r0, %0" : "=m"(p.b) : "r"(x) : "r0");
  return p.a + p.b;
}
