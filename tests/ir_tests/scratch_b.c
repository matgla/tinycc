__attribute__((noinline)) int g1(int x, int y)
{
  struct { int a, b; } p = { x, y };
  return p.a;
}
__attribute__((noinline)) int g2(int x, int y)
{
  struct { int a, b; } p = { x, y };
  int r;
  __asm__("" : : "m"(p.a));
  return p.b;
}
