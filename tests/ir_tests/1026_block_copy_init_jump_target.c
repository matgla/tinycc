#include <stdio.h>

union u
{
  struct
  {
    int a, b, c, d;
  } s;
  short h;
  unsigned char bytes[128];
};

static unsigned out_a, out_h, out_mid;

__attribute__((noinline)) static void dirty_stack(void)
{
  volatile unsigned char buf[256];
  for (int i = 0; i < (int)sizeof buf; i++)
    buf[i] = 0xaa;
}

__attribute__((noinline)) static void capture(const union u *p, int k)
{
  out_h = (unsigned short)p->h;
  if (!k)
  {
    out_a = (unsigned)p->s.a;
    out_mid = p->bytes[64];
  }
}

__attribute__((noinline)) static void f(int k)
{
  if (k)
    goto L;
  union u x = {.s = {0x11223344}};
L:
  x.h = 0x1234;
  capture(&x, k);
}

int main(void)
{
  dirty_stack();
  f(1);
  printf("%04x\n", out_h);
  f(0);
  printf("%08x %04x %02x\n", out_a, out_h, out_mid);
  return 0;
}
