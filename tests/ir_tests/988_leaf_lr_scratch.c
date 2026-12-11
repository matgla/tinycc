/* Leaf functions whose prologue pushes callee-saved registers also save LR
 * (pop {..., pc} returns), and the code generator uses the saved LR as a
 * scratch register.  Each leaf here runs out of allocatable registers, so
 * spilled operands need scratch registers inside loops; some return early,
 * some return 64-bit values, one dispatches through a switch table, one
 * returns from inside the loop. */
#include <stdio.h>
#include <string.h>

typedef unsigned char u8;

static int tab[2048];
static u8 in[3 * 64], o0[64], o1[64], o2[64];

/* jpeg rgb_ycc_convert's shape: 14 values live in the pixel loop. */
__attribute__((noinline)) void convert(const int *ctab, const u8 *inptr, u8 *p0, u8 *p1, u8 *p2, unsigned n)
{
  for (unsigned col = 0; col < n; col++) {
    int r = inptr[0], g = inptr[1], b = inptr[2];
    inptr += 3;
    p0[col] = (u8)((ctab[r] + ctab[g + 256] + ctab[b + 512]) >> 16);
    p1[col] = (u8)((ctab[r + 768] + ctab[g + 1024] + ctab[b + 1280]) >> 16);
    p2[col] = (u8)((ctab[r + 1280] + ctab[g + 1536] + ctab[b + 1792]) >> 16);
  }
}

/* The real one: rows of pointers, an output row index, the column count
 * read from a struct -- one value more than the register file. */
struct conv { int width; int *ctab; };
__attribute__((noinline)) void convert_rows(const struct conv *cv, u8 **input_buf, u8 ***output_buf,
                                            unsigned output_row, int num_rows)
{
  int *ctab = cv->ctab;
  unsigned num_cols = (unsigned)cv->width;
  while (--num_rows >= 0) {
    const u8 *inptr = *input_buf++;
    u8 *p0 = output_buf[0][output_row];
    u8 *p1 = output_buf[1][output_row];
    u8 *p2 = output_buf[2][output_row];
    output_row++;
    for (unsigned col = 0; col < num_cols; col++) {
      int r = inptr[0], g = inptr[1], b = inptr[2];
      inptr += 3;
      p0[col] = (u8)((ctab[r] + ctab[g + 256] + ctab[b + 512]) >> 16);
      p1[col] = (u8)((ctab[r + 768] + ctab[g + 1024] + ctab[b + 1280]) >> 16);
      p2[col] = (u8)((ctab[r + 1280] + ctab[g + 1536] + ctab[b + 1792]) >> 16);
    }
  }
}

/* Early return, a 64-bit result, and more live values than registers. */
__attribute__((noinline)) unsigned long long mix(const unsigned *a, int n, unsigned k0, unsigned k1, unsigned k2,
                                                 unsigned k3)
{
  if (n <= 0)
    return 0x1234;
  unsigned s0 = k0, s1 = k1, s2 = k2, s3 = k3, s4 = 1, s5 = 2, s6 = 3, s7 = 4, s8 = 5;
  for (int i = 0; i < n; i++) {
    unsigned v = a[i];
    s0 += v ^ s8;
    s1 ^= v + s0;
    s2 += (v >> 3) | s1;
    s3 -= v * 7 + s2;
    s4 += s3 ^ (v << 5);
    s5 ^= s4 + i;
    s6 += s5 >> 2;
    s7 ^= s6 * 3;
    s8 += s7 + k2;
  }
  return ((unsigned long long)(s0 ^ s2 ^ s4 ^ s6 ^ s8) << 32) | (s1 + s3 + s5 + s7);
}

/* Switch table and a return from inside the loop. */
__attribute__((noinline)) int machine(const u8 *prog, int len, int x, int y, int z)
{
  int acc = 0, a = x, b = y, c = z, d = x ^ y, e = y ^ z, f = z ^ x, g = 7, h = 9;
  for (int pc = 0; pc < len; pc++) {
    switch (prog[pc] & 7) {
    case 0: acc += a; a = b + c; break;
    case 1: acc ^= b; b = c - d; break;
    case 2: acc -= c; c = d * e; break;
    case 3: acc += d; d = e ^ f; break;
    case 4: acc ^= e; e = f + g; break;
    case 5: acc -= f; f = g - h; break;
    case 6: acc += g * h; g = h + a; h = a ^ b; break;
    default:
      if (acc > 100000)
        return acc ^ a ^ b ^ c ^ d ^ e ^ f ^ g ^ h;
      acc += pc;
      break;
    }
  }
  return acc + a + b + c + d + e + f + g + h;
}

int main(void)
{
  unsigned seed = 99;
  for (int i = 0; i < 2048; i++) {
    seed = seed * 1103515245u + 12345u;
    tab[i] = (int)(seed >> 8);
  }
  for (int i = 0; i < 3 * 64; i++) {
    seed = seed * 1103515245u + 12345u;
    in[i] = (u8)(seed >> 16);
  }
  convert(tab, in, o0, o1, o2, 64);
  unsigned h = 0;
  for (int i = 0; i < 64; i++)
    h = h * 33 + o0[i] + 7u * o1[i] + 13u * o2[i];
  printf("convert %08x\n", h);
  {
    static u8 rows_in[4][3 * 16], ra[4][16], rb[4][16], rc[4][16];
    u8 *ib[4], *oa[4], *ob[4], *oc[4], **ob3[3] = {oa, ob, oc};
    struct conv cv = {16, tab};
    for (int r = 0; r < 4; r++) {
      ib[r] = rows_in[r];
      oa[r] = ra[r], ob[r] = rb[r], oc[r] = rc[r];
      for (int i = 0; i < 48; i++)
        rows_in[r][i] = in[(r * 48 + i * 5) % 192];
    }
    convert_rows(&cv, ib + 1, ob3, 1, 3);
    h = 0;
    for (int r = 0; r < 4; r++)
      for (int i = 0; i < 16; i++)
        h = h * 31 + ra[r][i] + 3u * rb[r][i] + 5u * rc[r][i];
    printf("convert_rows %08x\n", h);
  }
  unsigned a[50];
  for (int i = 0; i < 50; i++)
    a[i] = (unsigned)tab[i * 7] ^ (unsigned)i;
  unsigned long long m = mix(a, 50, 1, 2, 3, 4);
  printf("mix %08x%08x %llx\n", (unsigned)(m >> 32), (unsigned)m, mix(a, 0, 1, 2, 3, 4));
  u8 prog[200];
  for (int i = 0; i < 200; i++) {
    seed = seed * 1103515245u + 12345u;
    prog[i] = (u8)(seed >> 20);
  }
  printf("machine %d %d\n", machine(prog, 200, 3, 5, 11), machine(prog, 40, -3, 8, 1));
  return 0;
}
