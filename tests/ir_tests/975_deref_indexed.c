/* ssa:deref_indexed: a load folded into an arithmetic operand through
 * `base + (i << s)`, `base + #k` or `a + b` becomes a LOAD_INDEXED once SSA has
 * made the base a register (a local pointer variable, a struct member array).
 * Checks the narrow loads keep their signedness, negative and large indices,
 * both operands of one instruction dereferenced, a store between the address
 * and its use (the load must not move above it), a volatile read, and a base
 * redefined between the address and the use. */
#include <stdio.h>
#include <limits.h>

#define N __attribute__((noinline))

typedef unsigned int u32;
typedef struct { u32 P[18]; u32 S[1024]; } Key;

static Key key;

/* Blowfish's round function: the base is a local copy of a member array. */
N u32 bf_f(u32 r, Key *k)
{
  const u32 *S = k->S;
  return ((S[r >> 24] + S[0x100 + ((r >> 16) & 0xff)]) ^ S[0x200 + ((r >> 8) & 0xff)]) + S[0x300 + (r & 0xff)];
}

typedef struct { int tag; short s[8]; unsigned short us[8]; signed char sc[8]; unsigned char uc[8]; int w[8]; } Mix;

N int narrow_sum(Mix *m, int i, int j)
{
  const short *s = m->s;
  const unsigned short *us = m->us;
  const signed char *sc = m->sc;
  const unsigned char *uc = m->uc;
  return (s[i] + us[j]) * 3 - (sc[i] ^ uc[j]) + (s[j] - us[i]);
}

/* Displacements, negative too, and a register index on a byte array. */
N int disp(int *p, unsigned char *b, int i)
{
  int *q = p + 4;
  return (q[-3] + q[2]) ^ (q[-4] - q[1]) + (b[i] | 0x100) + (b[i + 1] & 0x7f);
}

/* A store through an aliasing pointer between the address and the use. */
N int store_between(int *a, int *alias, int i)
{
  int *base = a + 1;
  int *t = base + i;
  int r;
  *alias = 77;
  r = 5 + *t;
  return r;
}

/* The base is redefined between the address and its use. */
N int base_redefined(int *a, int n)
{
  int *p = a;
  int s = 0;
  for (int i = 0; i < n; i++) {
    int *q = p + (i & 3);
    p = a + 4;
    s += 1 + *q;
    p = a;
  }
  return s;
}

N int vol(volatile int *v, int i)
{
  volatile int *b = v;
  return b[i] + b[i + 1] * 2;
}

/* Indices at the extremes the scaled form must reproduce. */
N int extremes(int *mid, int i)
{
  int *b = mid;
  return (int)((unsigned)b[i] - (unsigned)b[-i]) ^ (b[i - 1] ^ b[1 - i]);
}

N int cmp_deref(u32 *t, int i, u32 x)
{
  u32 *b = t + 2;
  return x < b[i] ? 1 : (x == b[i + 1] ? 2 : 3);
}

int main(void)
{
  for (int i = 0; i < 1024; i++)
    key.S[i] = (u32)i * 2654435761u + 12345u;
  u32 acc = 0;
  u32 r = 0x01234567u;
  for (int i = 0; i < 64; i++) {
    r = bf_f(r, &key) ^ (r << 3);
    acc += r;
  }
  printf("bf %u %u\n", acc, bf_f(0xffffffffu, &key));

  Mix m = {0};
  for (int i = 0; i < 8; i++) {
    m.s[i] = (short)(i & 1 ? -30000 + i : 32767 - i);
    m.us[i] = (unsigned short)(65535 - i * 3);
    m.sc[i] = (signed char)(i & 1 ? -128 + i : 127 - i);
    m.uc[i] = (unsigned char)(255 - i);
    m.w[i] = i * 100;
  }
  int ns = 0;
  for (int i = 0; i < 8; i++)
    for (int j = 0; j < 8; j++)
      ns = ns * 7 + narrow_sum(&m, i, j);
  printf("narrow %d %d %d\n", ns, narrow_sum(&m, 1, 0), narrow_sum(&m, 7, 7));

  int arr[16];
  unsigned char bytes[16];
  for (int i = 0; i < 16; i++) {
    arr[i] = i * i - 50;
    bytes[i] = (unsigned char)(250 - i * 13);
  }
  printf("disp %d %d\n", disp(arr, bytes, 0), disp(arr + 2, bytes, 14));

  int a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  printf("store %d %d\n", store_between(a, &a[3], 2), store_between(a, &a[0], 0));
  printf("redef %d\n", base_redefined(a, 9));

  volatile int va[4] = {10, 20, 30, 40};
  printf("vol %d %d\n", vol(va, 0), vol(va, 2));

  int big[9] = {INT_MIN, -3, -2, -1, 0, 1, 2, 3, INT_MAX};
  printf("ext %d %d %d\n", extremes(big + 4, 0), extremes(big + 4, 3), extremes(big + 4, -3));

  u32 tab[8] = {0, 0, 5, 9, 0xffffffffu, 3, 7, 1};
  printf("cmp %d %d %d %d\n", cmp_deref(tab, 0, 4), cmp_deref(tab, 0, 9), cmp_deref(tab, 1, 3), cmp_deref(tab, 2, 0xffffffffu));
  return 0;
}
