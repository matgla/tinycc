/* char and short loops the x86_64 vectorizer computes in 16 / 8 lanes:
 * every value ends in a char/short store and each operation is exact in
 * the low bits (+ - & | ^, and * << on shorts).  Right shifts, char
 * multiplies and reductions need the int values: those loops stay scalar. */
#include <stdio.h>

#define N 77

__attribute__((noinline)) void badd(unsigned char *p, const unsigned char *q, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = p[i] + q[i];
}

__attribute__((noinline)) void bmix(signed char *p, const signed char *q, int k, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = (q[i] & 0x3c) | (p[i] - k) ^ (signed char)i;
}

__attribute__((noinline)) void biota(unsigned char *p, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = i * 3 + 250 - i - i;
}

__attribute__((noinline)) void sops(short *p, const short *q, int k, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = ((p[i] ^ q[i]) * k - 3) << 2;
}

__attribute__((noinline)) void ushl(unsigned short *p, const unsigned short *q, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = (q[i] << 5) + (unsigned short)(i * 1000) - -q[i];
}

/* one element of the same array every iteration (checked) */
__attribute__((noinline)) void bfirst(unsigned char *p, const unsigned char *f, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = p[i] + f[0];
}

/* these need the int values: scalar */
__attribute__((noinline)) void bshr(unsigned char *p, const unsigned char *q, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = (p[i] + q[i]) >> 1;
}

__attribute__((noinline)) void bmul(unsigned char *p, const unsigned char *q, int n)
{
  for (int i = 0; i < n; i++)
    p[i] = p[i] * q[i];
}

__attribute__((noinline)) int bsum(const signed char *p, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += p[i] * 2;
  return s;
}

/* chars into ints: mixed widths stay scalar */
__attribute__((noinline)) void widen(int *d, const unsigned char *s, int n)
{
  for (int i = 0; i < n; i++)
    d[i] = s[i] + 1;
}

static unsigned hash(const void *v, int n)
{
  const unsigned char *b = v;
  unsigned h = 2166136261u;
  for (int i = 0; i < n; i++)
    h = (h ^ b[i]) * 16777619u;
  return h;
}

int main(void)
{
  unsigned char p[N], q[N];
  signed char sp[N], sq[N];
  short w[N], v[N];
  unsigned short uw[N], uv[N];
  int d[N];
  for (int n = 0; n <= 40; n += 3)
  {
    for (int i = 0; i < N; i++)
    {
      p[i] = (unsigned char)(i * 37 + 11);
      q[i] = (unsigned char)(i * 101 + 7);
      sp[i] = (signed char)(i * 29 - 60);
      sq[i] = (signed char)(i * 53 + 3);
      w[i] = (short)(i * 3001 - 20000);
      v[i] = (short)(i * 977 + 5);
      uw[i] = (unsigned short)(i * 4099);
      uv[i] = (unsigned short)(i * 1013 + 60000);
    }
    badd(p, q, n);
    bmix(sp, sq, 77, n);
    sops(w, v, -13, n);
    ushl(uw, uv, n);
    printf("%d: %u %u %u %u\n", n, hash(p, N), hash(sp, N), hash(w, sizeof w), hash(uw, sizeof uw));
  }
  biota(p, N);
  printf("iota: %u\n", hash(p, N));
  bfirst(p + 1, p + 5, 40);
  printf("first: %u\n", hash(p, N));
  badd(p + 1, p, 50);
  printf("overlap: %u\n", hash(p, N));
  badd(p, p + 1, 50);
  printf("overlap2: %u\n", hash(p, N));
  bshr(p, q, N);
  bmul(q, p, N);
  printf("scalar: %u %u %d\n", hash(p, N), hash(q, N), bsum(sp, N));
  widen(d, p, N);
  printf("widen: %u\n", hash(d, sizeof d));
  return 0;
}
