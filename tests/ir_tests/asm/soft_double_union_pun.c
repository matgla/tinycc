/* sl_forward: the union's double and its bits are one register pair -- no
   frame round trip. */
typedef unsigned long long u64;
double neg(double a)
{
  union { double d; u64 u; } x, r;
  x.d = a;
  r.u = x.u ^ (1ull << 63);
  return r.d;
}
