#include <stdio.h>

__attribute__((noinline)) void s(_Complex short z)
{
  printf("rt %d %d %d %d\n", z == -1, z == (_Complex short)-1,
         z == (_Complex short)(-1 + 1i), z != -1);
}

__attribute__((noinline)) void c(_Complex signed char z)
{
  printf("rtchar %d %d\n", z == -1, z == (_Complex signed char)-1);
}

__attribute__((noinline)) void u(_Complex unsigned short z)
{
  printf("rtu %d %d\n", z == (_Complex unsigned short)65535,
         z == (_Complex unsigned short)(-1 + 0i));
}

int main(void)
{
  s(-1);
  c(-1);
  u(-1);
  printf("c1 %d\n", (_Complex short)-1 == -1);
  printf("c2 %d\n", (_Complex short)(-1 + 0i) == (_Complex int)-1);
  printf("c3 %d\n", (_Complex signed char)(-1 + 0i) == -1);
  printf("c4 %d\n", (_Complex short)(-1 + -2i) == (_Complex short)(-1 - 2i));
  printf("c5 %d\n", (_Complex signed char)(-1 + -1i) == (_Complex int)(-1 - 1i));
  printf("c6 %d\n", (_Complex unsigned short)(-1 + 0i) == (_Complex int)65535);
  printf("c7 %d\n", (_Complex unsigned short)(-1 + 0i) == -1);
  printf("c8 %d\n", (_Complex short)1 == -1);
  printf("c9 %d\n", (_Complex short)(-1 + -2i) != (_Complex short)(-1 - 2i));
  printf("c10 %d\n", (_Complex short)(-1 + 1i) != (_Complex short)(-1 - 1i));
  printf("c11 %d\n", (_Complex long long)-1 == -1);
  printf("c12 %d\n", (_Complex unsigned short)-1 == (_Complex unsigned short)65535);
  return 0;
}
