__attribute__((noinline)) int wm_readonly(int x)
{
  struct { int a, b; } p = { 1, 2 };
  asm volatile("mov r0, %1\n\tstr r0, %0" : "=m"(p.b) : "r"(x) : "r0");
  return p.b;
}
