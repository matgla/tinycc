#include <stdio.h>

struct w3 { unsigned a, b, c; };

__attribute__((noinline)) unsigned u3(unsigned k, struct w3 s, unsigned m)
{
  return k * 7u + s.a * 100000u + s.b * 1000u + s.c * 10u + m;
}

/* One store through &x between the two reads of x.  The two-store form
 * (a second *q after the second struct) also needs
 * dce-overwrite-stores-misses-read-of-addrtaken-param.md and
 * ptr-store-dse-misses-read-of-addrtaken-param.md fixed; that form is
 * registered separately as an xfail test. */
__attribute__((noinline)) unsigned e2(unsigned x, unsigned y, unsigned z)
{
  unsigned *q = &x;
  struct w3 s = {x, y, z};
  *q = 99;
  struct w3 t = {x, y, z};
  return u3(x, s, 1) * 3u + u3(x, t, 2);
}

__attribute__((noinline)) int f(short s, unsigned short us)
{
  short *ps = &s;
  unsigned short *pus = &us;
  *ps = (short)(s * 2);
  *pus = (unsigned short)(us + 1);
  return (int)s * 1000 + (int)us;
}

/* Same shape on a local instead of a parameter. */
__attribute__((noinline)) unsigned g(unsigned y, unsigned z)
{
  unsigned x = 1;
  unsigned *q = &x;
  struct w3 s = {x, y, z};
  *q = 99;
  struct w3 t = {x, y, z};
  *q = 5;
  return u3(x, s, 1) * 3u + u3(x, t, 2);
}

/* Address taken, but the store goes through the address of a different
 * variable; the reload of x must still see the value before the store. */
__attribute__((noinline)) unsigned h(unsigned x, unsigned y)
{
  unsigned *q = &y;
  unsigned a = x;
  *q = 99;
  unsigned b = x;
  return a * 1000u + b;
}

/* No intervening store: both loads see the incoming value. */
__attribute__((noinline)) unsigned plain(unsigned x, unsigned y, unsigned z)
{
  struct w3 s = {x, y, z};
  struct w3 t = {x, y, z};
  return u3(x, s, 1) + u3(x, t, 2);
}

int main(void)
{
  printf("%u\n", e2(1, 2, 3));
  printf("%d\n", f(1000, 50000));
  printf("%u\n", g(2, 3));
  printf("%u\n", h(7, 8));
  printf("%u\n", plain(1, 2, 3));
  return 0;
}
