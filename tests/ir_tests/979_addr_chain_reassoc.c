/* ssa:reassoc addr_chain: `*p++` read or written several times in a row is
 * `T1 = p + 1; T2 = T1 + 1; ...`, each T read through.  T2 becomes p + 2 so
 * T1 keeps only its address uses and folds into a displacement.  The shapes
 * that must NOT fold: a store through T1 after the pointer's next value is
 * computed in a loop (jpeg's h2v2_fancy_upsample, `*outptr++ = a; *outptr++ =
 * b;` -- folded, b landed at [outptr', #1] since outptr' shares outptr's
 * register), and a pointer whose intermediate value is used as a value. */
#include <stdio.h>

#define N __attribute__((noinline))

static unsigned char inb[64], outb[200];

N void compresscontig(unsigned char *out, const unsigned char *rgb, unsigned n)
{
  int v, red = 28, green = 151, blue = 77;
  while (n-- > 0) {
    v = red * (*rgb++);
    v += green * (*rgb++);
    v += blue * (*rgb++);
    *out++ = v >> 8;
  }
}

/* jpeg's fancy upsampler: two stores per column through one pointer. */
N void upsample(const unsigned char *in, unsigned char *out, int width)
{
  int thiscol = in[0] * 3 + in[1], lastcol = thiscol, nextcol;
  in += 2;
  *out++ = (thiscol * 4 + 8) >> 4;
  *out++ = (thiscol * 3 + thiscol + 7) >> 4;
  for (int c = width - 2; c > 0; c--) {
    nextcol = *in++ * 3;
    nextcol += *in++;
    *out++ = (thiscol * 3 + lastcol + 8) >> 4;
    *out++ = (thiscol * 3 + nextcol + 7) >> 4;
    lastcol = thiscol;
    thiscol = nextcol;
  }
  *out++ = (thiscol * 3 + lastcol + 8) >> 4;
  *out++ = (thiscol * 4 + 7) >> 4;
}

/* jpeg-6a's h2v2_fancy_upsample, as written there (the miscompiled shape
 * needs the row loops around the column loop). */
struct comp { int downsampled_width; };
N void h2v2(int max_v, const struct comp *compptr, unsigned char **input_data, unsigned char **output_data)
{
  unsigned char *inptr0, *inptr1, *outptr;
  int thiscolsum, lastcolsum, nextcolsum;
  unsigned colctr;
  int inrow = 0, outrow = 0, v;
  while (outrow < max_v) {
    for (v = 0; v < 2; v++) {
      inptr0 = input_data[inrow];
      if (v == 0)
        inptr1 = input_data[inrow - 1];
      else
        inptr1 = input_data[inrow + 1];
      outptr = output_data[outrow++];
      thiscolsum = *inptr0++ * 3 + *inptr1++;
      nextcolsum = *inptr0++ * 3 + *inptr1++;
      *outptr++ = (unsigned char)((thiscolsum * 4 + 8) >> 4);
      *outptr++ = (unsigned char)((thiscolsum * 3 + nextcolsum + 7) >> 4);
      lastcolsum = thiscolsum;
      thiscolsum = nextcolsum;
      for (colctr = compptr->downsampled_width - 2; colctr > 0; colctr--) {
        nextcolsum = *inptr0++ * 3 + *inptr1++;
        *outptr++ = (unsigned char)((thiscolsum * 3 + lastcolsum + 8) >> 4);
        *outptr++ = (unsigned char)((thiscolsum * 3 + nextcolsum + 7) >> 4);
        lastcolsum = thiscolsum;
        thiscolsum = nextcolsum;
      }
      *outptr++ = (unsigned char)((thiscolsum * 3 + lastcolsum + 8) >> 4);
      *outptr++ = (unsigned char)((thiscolsum * 4 + 7) >> 4);
    }
    inrow++;
  }
}

/* The intermediate pointer is also a value: it must stay. */
N const unsigned char *mid_value(const unsigned char *p, unsigned *sum)
{
  const unsigned char *q = p + 1;
  *sum = p[0] + q[0] + q[1] * 3;
  return q;
}

/* Writes then reads back through the bumped pointer. */
N int rw(int *p, int n)
{
  int s = 0;
  for (int i = 0; i < n; i++) {
    *p++ = i;
    *p++ = i * 2;
    s += p[-1] - p[-2];
  }
  return s;
}

int main(void)
{
  for (int i = 0; i < 64; i++)
    inb[i] = (unsigned char)(i * 53 + 17);
  compresscontig(outb, inb, 20);
  unsigned h = 0;
  for (int i = 0; i < 20; i++)
    h = h * 31 + outb[i];
  printf("compress %u\n", h);
  upsample(inb, outb, 30);
  h = 0;
  for (int i = 0; i < 60; i++)
    h = h * 31 + outb[i];
  printf("upsample %u %u %u %u\n", h, outb[0], outb[3], outb[59]);
  {
    unsigned char *in_rows[4] = {inb, inb + 16, inb + 32, inb + 48};
    unsigned char *out_rows[4] = {outb, outb + 40, outb + 80, outb + 120};
    struct comp c = {15};
    h2v2(2, &c, in_rows + 1, out_rows);
  }
  h = 0;
  for (int i = 0; i < 160; i++)
    h = h * 31 + outb[i];
  printf("h2v2 %u %u %u %u\n", h, outb[1], outb[2], outb[58]);
  unsigned s;
  const unsigned char *q = mid_value(inb + 5, &s);
  printf("mid %d %u\n", (int)(q - inb), s);
  int w[40];
  int r = rw(w, 20);
  printf("rw %d %d %d\n", r, w[1], w[39]);
  return 0;
}
