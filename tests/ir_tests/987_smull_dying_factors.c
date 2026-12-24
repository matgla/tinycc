/* 64-bit products of two 32-bit factors that die at the multiply, with every
 * other register taken: the allocator gives the product the factors'
 * registers (SMULL/UMULL may overlap their sources on Thumb-2) instead of a
 * frame slot.  Covers crossed factor registers, a square (one factor twice),
 * both halves of the product read, unsigned products, a product live across
 * a call, and a switch table inside the hot loop. */
#include <stdio.h>

typedef int fx;
typedef long long fx64;
typedef unsigned long long u64;

#define MUL(x, y) ((fx)(((fx64)(x) * (y)) >> 28))

static fx D[17][32];
static fx F[2][16][8];
static fx out[64];

__attribute__((noinline)) void synth(fx *pcm1, const fx (*fe)[8], const fx (*fo)[8], const fx (*Dp)[32],
                                     int pe, int po)
{
  fx *pcm2 = pcm1 + 30;
  for (int sb = 1; sb < 16; ++sb) {
    const fx *ptr;
    fx lo;
    ++fe;
    ++Dp;
    ptr = *Dp + po;
    lo = MUL((*fo)[0], ptr[0]);
    lo += MUL((*fo)[1], ptr[14]);
    lo += MUL((*fo)[2], ptr[12]);
    lo += MUL((*fo)[3], ptr[10]);
    lo = -lo;
    ptr = *Dp + pe;
    lo += MUL((*fe)[7], ptr[2]);
    lo += MUL((*fe)[6], ptr[4]);
    lo += MUL(ptr[6], (*fe)[5]);
    *pcm1++ = lo;
    ptr = *Dp - pe;
    lo = MUL((*fe)[0], ptr[15]);
    lo += MUL((*fe)[1], ptr[17]);
    ptr = *Dp - po;
    lo += MUL((*fo)[7], ptr[29]);
    lo += MUL((*fo)[6], ptr[27]);
    *pcm2-- = lo;
    ++fo;
  }
}

/* Both halves of each product feed the result; one factor squared. */
__attribute__((noinline)) u64 halves(const int *a, const int *b, int n, int k0, int k1, int k2, int k3)
{
  u64 acc = 0;
  unsigned x0 = 1, x1 = 2, x2 = 3, x3 = 4;
  for (int i = 0; i < n; i++) {
    fx64 p = (fx64)a[i] * b[i];
    fx64 q = (fx64)a[i] * a[i];
    u64 u = (u64)(unsigned)b[i] * (unsigned)(a[i] ^ k2);
    x0 += (unsigned)(p >> 32) ^ k0;
    x1 += (unsigned)p + k1;
    x2 ^= (unsigned)(q >> 7) + (unsigned)(q >> 40);
    x3 += (unsigned)(u >> 32) - (unsigned)u + k3;
    acc += (u64)x0 * 3 + x1 + ((u64)x2 << 3) + x3;
  }
  return acc ^ ((u64)x0 << 32) ^ x1 ^ x2 ^ x3;
}

__attribute__((noinline)) int sink(int v) { return v * 7 + 1; }

/* A product live across a call and a switch table in the loop body. */
__attribute__((noinline)) fx64 across(const int *a, const int *b, int n, int s0, int s1, int s2)
{
  fx64 total = 0;
  int r0 = 0, r1 = 0, r2 = 0, r3 = 0;
  for (int i = 0; i < n; i++) {
    fx64 p = (fx64)a[i] * b[n - 1 - i];
    switch ((a[i] ^ i) & 7) {
    case 0: r0 += s0; break;
    case 1: r1 -= s1; break;
    case 2: r2 ^= s2; break;
    case 3: r3 += r0 - r1; break;
    case 4: r0 = sink(r0); break;
    case 5: r1 += (int)(p >> 33); break;
    case 6: r2 -= (int)p; break;
    default: r3 ^= i; break;
    }
    int t = sink(r1 + r2);
    total += p + t + ((fx64)r0 * r3 >> 3);
  }
  return total ^ ((fx64)r0 << 20) ^ r1 ^ r2 ^ r3;
}

int main(void)
{
  unsigned seed = 12345;
  for (int i = 0; i < 17; i++)
    for (int j = 0; j < 32; j++) {
      seed = seed * 1103515245u + 12345u;
      D[i][j] = (fx)(seed >> 3) - (1 << 28);
    }
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 16; j++)
      for (int k = 0; k < 8; k++) {
        seed = seed * 1103515245u + 12345u;
        F[i][j][k] = (fx)(seed >> 4) - (1 << 27);
      }
  for (int phase = 0; phase < 4; phase++) {
    synth(out, F[0], F[1], (const fx (*)[32])&D[0][16 - phase - 1], phase & ~1, ((phase - 1) & 0xf) | 1);
    unsigned h = 0;
    for (int i = 0; i < 64; i++)
      h = h * 31 + (unsigned)out[i];
    printf("synth %d: %08x %d %d\n", phase, h, out[0], out[30]);
  }
  int a[40], b[40];
  for (int i = 0; i < 40; i++) {
    seed = seed * 1103515245u + 12345u;
    a[i] = (int)seed;
    seed = seed * 1103515245u + 12345u;
    b[i] = (int)(seed ^ 0x5a5a5a5au);
  }
  u64 hv = halves(a, b, 40, 7, -3, 0x1234567, 99);
  printf("halves: %08x%08x\n", (unsigned)(hv >> 32), (unsigned)hv);
  fx64 av = across(a, b, 40, 5, 11, 0x77);
  printf("across: %08x%08x\n", (unsigned)((unsigned long long)av >> 32), (unsigned)av);
  return 0;
}
