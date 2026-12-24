/* Two `*out++ = v;` stores through a pointer parameter: the parameter is
 * redefined between them.  x86_64 writes a 64-bit `p++` back to the
 * parameter with a STORE (`T <- P + 1; P <- T [STORE]`); ssa:ptr_store_dse
 * took P for never redefined, gave both stores one address and deleted the
 * first (MiBench pgp's radix-64 decoder, ghostscript). */
#include <stdio.h>

void dup2(const unsigned char *in, char *out, int n)
{
  unsigned c1, c2;
  int j;
  while (n--)
  {
    c1 = *in++;
    c2 = *in++;
    j = (c1 << 2) | (c2 >> 4);
    *out++ = j;
    *out++ = j;
  }
}

void fill3(short *p, int v)
{
  *p++ = v;
  *p++ = v + 1;
  *p++ = v + 2;
}

void words(int *w, int a, int b)
{
  *w++ = a;
  *w++ = b;
  *w = a + b;
}

int main(void)
{
  char o[6];
  short s[3];
  int w[3];
  dup2((const unsigned char *)"ABCDEF", o, 3);
  printf("%02x %02x %02x %02x %02x %02x\n", o[0] & 255, o[1] & 255, o[2] & 255, o[3] & 255,
         o[4] & 255, o[5] & 255);
  fill3(s, 7);
  printf("%d %d %d\n", s[0], s[1], s[2]);
  words(w, 3, 4);
  printf("%d %d %d\n", w[0], w[1], w[2]);
  return 0;
}
