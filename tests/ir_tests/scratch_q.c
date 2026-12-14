__attribute__((noinline)) long long d(long long x)
{
  struct { long long q; } u = { x };
  int lo;
  asm("ldr %0, %1" : "=r"(lo) : "m"(u.q));
  return lo;
}
