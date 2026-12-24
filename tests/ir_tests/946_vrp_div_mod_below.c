/* ssa:vrp x % k is x and x / k is 0 for 0 <= x < k: a constant k above x's
 * range, a register k above x by relation (i < n), an unsigned k at or above
 * 2^31.  Results must match the plain arithmetic. */
#include <stdio.h>

#define NOINLINE __attribute__((noinline))

int g[64];

NOINLINE int const_mod(int n)
{
  int s = 0;
  for (int i = 0; i < n && i < 10; i++)
    s += g[i % 10] + i / 10 + i % 16;
  return s;
}

NOINLINE int reg_mod(int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += i % n + 1000 * (i / n);
  return s;
}

NOINLINE unsigned uns_mod(unsigned n)
{
  unsigned s = 0, m = n > 15 ? 15 : n;
  for (unsigned i = 0; i < m; i++)
    s += i % 16u + i / 16u + i % 0x80000001u + i / 0x80000001u;
  return s;
}

NOINLINE int byte_mod(const unsigned char *p, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++)
    s += p[i] % 256 + p[i] / 256 + (p[i] & 31) % 32;
  return s;
}

NOINLINE int rel_mod(int i, int k)
{
  if (i >= 0 && i < k)
    return i % k * 10 + i / k;
  return -1;
}

int main(void)
{
  unsigned char bytes[50];
  for (int i = 0; i < 64; i++)
    g[i] = i * i - 50;
  for (int i = 0; i < 50; i++)
    bytes[i] = (unsigned char)(i * 61 + 7);
  printf("const_mod %d %d %d\n", const_mod(0), const_mod(4), const_mod(100));
  printf("reg_mod %d %d %d\n", reg_mod(0), reg_mod(1), reg_mod(33));
  printf("uns_mod %u %u %u\n", uns_mod(0), uns_mod(7), uns_mod(4000000000u));
  printf("byte_mod %d %d\n", byte_mod(bytes, 0), byte_mod(bytes, 50));
  printf("rel_mod %d %d %d %d\n", rel_mod(0, 1), rel_mod(6, 7), rel_mod(7, 7), rel_mod(-1, 5));
  return 0;
}
