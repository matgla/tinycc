__attribute__((noinline)) int rd_struct_b(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  __asm__("ldr %0, %1" : "=r"(r) : "m"(p.b));
  return r;
}
