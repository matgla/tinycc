#include <stdio.h>
#include <string.h>

__attribute__((noinline)) static void barrier(void) {}

__attribute__((noinline)) static unsigned original_implicit_load(unsigned a, unsigned b)
{
  char buf[16] __attribute__((aligned(4)));
  unsigned *p = (unsigned *)buf;
  p[0] = a;
  p[1] = b;
  unsigned r0 = p[0];
  strcpy(buf, "abcdefgh");
  return r0 + p[0];
}

__attribute__((noinline)) static unsigned explicit_load(unsigned a, unsigned b)
{
  char buf[16] __attribute__((aligned(4)));
  unsigned *p = (unsigned *)buf;
  p[0] = a;
  p[1] = b;
  barrier();
  unsigned r0 = p[0];
  strcpy(buf, "abcdefgh");
  unsigned r1 = p[0];
  return r0 + r1;
}

__attribute__((noinline)) static unsigned fourteen_char_copy(unsigned a, unsigned b)
{
  char buf[16] __attribute__((aligned(4)));
  unsigned *p = (unsigned *)buf;
  p[0] = a;
  p[1] = b;
  barrier();
  unsigned r0 = p[0];
  strcpy(buf, "0123456789abcd");
  unsigned r1 = p[0];
  return r0 + r1;
}

int main(void)
{
  printf("%u\n", original_implicit_load(0x11223344, 0x55667788));
  printf("%u\n", explicit_load(0x11223344, 0x55667788));
  printf("%u\n", fourteen_char_copy(0x11223344, 0x55667788));
  return 0;
}
