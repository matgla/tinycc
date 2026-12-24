#include <stdio.h>

__attribute__((noinline)) int byte_sign(unsigned char *p)
{
  int a = *(signed char *)p;
  int b = *p;
  return a == b;
}

__attribute__((noinline)) int short_sign(unsigned short *p)
{
  int a = *(short *)p;
  int b = *p;
  return a < b;
}

__attribute__((noinline)) int char_width(unsigned *p)
{
  int a = *(signed char *)p;
  unsigned b = *p;
  return a == b;
}

__attribute__((noinline)) int zero_width(unsigned *p)
{
  int a = *(signed char *)p;
  unsigned b = *p;
  if (a == 0) {
    if (b == 0)
      return 1;
    return 0;
  }
  return 1;
}

__attribute__((noinline)) int same_type(unsigned char *p)
{
  int a = *p;
  int b = *p;
  return a == b;
}

__attribute__((noinline)) int positive_sign(unsigned char *p)
{
  int a = *(signed char *)p;
  int b = *p;
  return a == b;
}

__attribute__((noinline)) int positive_width(unsigned *p)
{
  int a = *(signed char *)p;
  unsigned b = *p;
  return a == b;
}

int main(void)
{
  unsigned char v = 200;
  unsigned short vs = 40000;
  unsigned vc = 200;
  unsigned vz = 256;
  unsigned char one = 1;
  unsigned one_u = 1;
  printf("%d\n", byte_sign(&v));
  printf("%d %d\n", short_sign(&vs), char_width(&vc));
  printf("%d\n", zero_width(&vz));
  printf("%d %d %d\n", same_type(&v), positive_sign(&one), positive_width(&one_u));
  return 0;
}
