#include <stdio.h>
#include <string.h>
__attribute__((noinline)) unsigned i4(unsigned *p, int k, int c)
{ unsigned char *b = (unsigned char *)p;
  if (c > 3) { p[k] = 5; } else { b[k * 4] = 5; }
  return p[k]; }
__attribute__((noinline)) unsigned im(unsigned *p, int c)
{ if (c > 3) { p[3] = 5; } else { *(unsigned char *)&p[3] = 5; }
  return p[3]; }
__attribute__((noinline)) unsigned ih(unsigned *p, int c)
{ if (c > 3) { *(unsigned short *)&p[2] = 5; } else { *(unsigned char *)&p[2] = 5; }
  return p[2]; }
__attribute__((noinline)) unsigned bb(unsigned char *p, int c)
{ if (c > 3) { p[4] = 5; } else { p[4] = 5; }
  return *(unsigned *)(p + 4); }
__attribute__((noinline)) unsigned bk(unsigned char *p, int k, int c)
{ if (c > 3) { p[k] = 5; } else { p[k] = 5; }
  return *(unsigned *)(p + k); }
__attribute__((noinline)) unsigned hk(unsigned short *p, int k, int c)
{ if (c > 3) { p[k] = 5; } else { p[k] = 5; }
  return *(unsigned *)(p + k); }
int main(void)
{ unsigned a[8];
  for (int c = 0; c < 8; c += 5) {
#define R(e) (memset(a, 0xAB, sizeof a), e)
    printf("%x ", R(i4(a, 3, c))); printf("%x ", R(im(a, c))); printf("%x ", R(ih(a, c)));
    printf("%x ", R(bb((unsigned char *)a, c))); printf("%x ", R(bk((unsigned char *)a, 8, c)));
    printf("%x\n", R(hk((unsigned short *)a, 4, c))); }
  return 0; }
