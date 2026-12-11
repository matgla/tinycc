/* ssa:vrp 64-bit ranges: every `return 77` below is unreachable, and the
   range of a 64-bit value proves it. */
typedef unsigned long long u64;
u64 mask_shift(u64 x)
{
  u64 m = (x & 0xFFFFFull) << 3;
  if (m >= (1ull << 40))
    return 77;
  return m;
}
u64 implicit_bit_sum(u64 x, u64 y)
{
  u64 a = x & ((1ull << 52) - 1), b = y & ((1ull << 52) - 1);
  a |= 1ull << 52;
  u64 s = (a << 3) + (b << 3);
  if (s == 0 || s >= (1ull << 57))
    return 77;
  return s;
}
int edge_shift(u64 m)
{
  if (m < (1ull << 56))
  {
    u64 t = m >> 3;
    if (t >= (1ull << 53))
      return 77;
    return (int)(t >> 30);
  }
  return 0;
}
u64 guarded_sub(u64 x, u64 y)
{
  u64 a = x & 0xFFFF, b = y & 0xFFFF;
  if (a >= b)
  {
    u64 d = a - b;
    if (d > 0xFFFF)
      return 77;
    return d;
  }
  return 0;
}
u64 variable_shift(u64 x, int c)
{
  u64 a = x & ((1ull << 56) - 1);
  if (c > 0 && c < 64)
  {
    u64 r = a >> c;
    if (r >= (1ull << 55))
      return 77;
    return r;
  }
  return 0;
}
u64 phi_hull(u64 x, int f)
{
  u64 m = f ? (x & 0xFF) : (x >> 60);
  if (m > 0xFF)
    return 77;
  return m;
}
/* the facts on each edge into a join bound the phi: x > 0 on one arm */
int phi_edge32(int a, int b)
{
  int x;
  if (a > 0)
    x = a;
  else
    x = b & 7;
  if (x < 0)
    return 77;
  return x;
}
u64 phi_edge64(u64 a, u64 b)
{
  u64 m;
  if (a < (1ull << 40))
    m = a;
  else
    m = b >> 30;
  if (m >= (1ull << 41))
    return 77;
  return m;
}
