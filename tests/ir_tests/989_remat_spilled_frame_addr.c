/* Values the allocator would spill for their whole range but can recompute:
 * the address of a local array (parked in a register at entry so indexed
 * accesses get a register base) and constants.  More values live across the
 * calls than there are callee-saved registers, so some of them lose their
 * register; the address/constant ones go back to being recomputed at each
 * use (ra:remat_spilled).  Loads, stores, compares, call arguments, a switch
 * table and a loop entered from two edges all read them. */
#include <stdio.h>

static unsigned acc = 7;
__attribute__((noinline)) int emit(int v) { acc = acc * 33 + (unsigned)v; return v & 3; }

/* jpeg encode_mcu_AC_refine's shape. */
__attribute__((noinline)) int refine(const short *blk, const unsigned char *order, int Ss, int Se, int Al, char *buf)
{
  int absvalues[64];
  int EOB = 0, r = 0, BR = 0, k;
  char *BR_buffer = buf;
  for (k = Ss; k <= Se; k++) {
    int temp = blk[order[k]];
    if (temp < 0)
      temp = -temp;
    temp >>= Al;
    absvalues[k] = temp;
    if (temp == 1)
      EOB = k;
  }
  for (k = Ss; k <= Se; k++) {
    int temp = absvalues[k];
    if (temp == 0) {
      r++;
      continue;
    }
    while (r > 15 && k <= EOB) {
      emit(0xF0 + EOB);
      r -= 16;
      BR_buffer = buf;
      BR = 0;
    }
    if (temp > 1) {
      BR_buffer[BR++] = (char)(temp & 1);
      continue;
    }
    emit((r << 4) + 1 + absvalues[Ss]);
    emit(blk[order[k]] < 0 ? 0 : 1);
    for (int i = 0; i < BR; i++)
      emit(BR_buffer[i] + absvalues[(i + k) & 63] * 0);
    BR_buffer = buf;
    BR = 0;
    r = 0;
  }
  return r * 1000 + BR * 10 + EOB + absvalues[Se];
}

/* Constants and two local arrays live across calls and a switch table. */
__attribute__((noinline)) unsigned consts(const unsigned *in, int n, unsigned s0, unsigned s1, unsigned s2, unsigned s3)
{
  unsigned hist[16] = {0}, last[8];
  unsigned a = s0, b = s1, c = s2, d = s3, e = s0 ^ s3, f = s1 ^ s2, g = 5, h = 9;
  for (int i = 0; i < 8; i++)
    last[i] = (unsigned)i * 0x01000193u;
  for (int i = 0; i < n; i++) {
    unsigned v = in[i];
    switch (v & 7) {
    case 0: a += v * 0x9e3779b9u; break;
    case 1: b ^= v + 0x85ebca6bu; break;
    case 2: c -= v ^ 0xc2b2ae35u; break;
    case 3: d += emit((int)(v ^ 0x27d4eb2fu)); break;
    case 4: e ^= last[v >> 29] + 0x165667b1u; break;
    case 5: f += hist[(v >> 4) & 15] * 0x9e3779b9u; break;
    case 6: g = g * 0x01000193u + v; break;
    default: h ^= v >> 3; break;
    }
    hist[v & 15] += emit((int)(a + b)) + 0x85ebca6bu;
    last[i & 7] = c ^ d ^ 0xc2b2ae35u;
  }
  unsigned t = 0;
  for (int i = 0; i < 16; i++)
    t = t * 31 + hist[i];
  for (int i = 0; i < 8; i++)
    t ^= last[i];
  return t + a + b + c + d + e + f + g + h;
}

int main(void)
{
  short blk[64];
  unsigned char order[64];
  char buf[128];
  unsigned seed = 4242;
  for (int i = 0; i < 64; i++) {
    seed = seed * 1103515245u + 12345u;
    int v = (int)((seed >> 16) % 9) - 4;
    if ((seed >> 8) % 3 == 0)
      v = 0;
    blk[i] = (short)(v * ((seed >> 24) & 3 ? 1 : 3));
    order[i] = (unsigned char)((i * 37) & 63);
  }
  int r1 = refine(blk, order, 1, 63, 0, buf);
  int r2 = refine(blk, order, 0, 40, 1, buf);
  printf("refine %d %d", r1, r2);
  printf(" acc %08x\n", acc);
  unsigned in[100];
  for (int i = 0; i < 100; i++) {
    seed = seed * 1103515245u + 12345u;
    in[i] = seed;
  }
  unsigned c1 = consts(in, 100, 1, 2, 3, 4);
  unsigned c2 = consts(in + 7, 50, 9, 8, 7, 6);
  printf("consts %08x %08x acc %08x\n", c1, c2, acc);
  return 0;
}
