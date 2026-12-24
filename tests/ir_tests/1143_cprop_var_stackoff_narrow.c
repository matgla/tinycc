#include <stdio.h>
int flag;
__attribute__((noinline)) void put8(signed char *p, int k) { if (flag) *p = (signed char)k; }
__attribute__((noinline)) void put8u(unsigned char *p, int k) { if (flag) *p = (unsigned char)k; }
__attribute__((noinline)) void put16(short *p, int k) { if (flag) *p = (short)k; }
__attribute__((noinline)) void put16u(unsigned short *p, int k) { if (flag) *p = (unsigned short)k; }
__attribute__((noinline)) void put32(int *p, int k) { if (flag) *p = k; }

__attribute__((noinline)) int f_signed_char(int k) {
  signed char c = -1;
  put8(&c, k);
  switch (c) {
  case 1: return 11;
  default: return 22;
  }
}
__attribute__((noinline)) int f_unsigned_char(int k) {
  unsigned char c = 255;
  put8u(&c, k);
  return c == 1 ? 11 : 22;
}
__attribute__((noinline)) int f_short(int k) {
  short s = -1;
  put16(&s, k);
  return s == 1 ? 11 : 22;
}
__attribute__((noinline)) int f_unsigned_short(int k) {
  unsigned short s = 65535;
  put16u(&s, k);
  return s == 1 ? 11 : 22;
}
__attribute__((noinline)) int f_int(int k) {
  int v = -1;
  put32(&v, k);
  return v == 1 ? 11 : 22;
}
__attribute__((noinline)) int f_no_alias(void) {
  signed char c = -1;
  return c == -1 ? 33 : 44;
}
int main(void) {
  flag = 1;
  printf("%d %d %d\n", f_signed_char(1), f_signed_char(-7), f_signed_char(2));
  printf("%d %d %d\n", f_unsigned_char(1), f_unsigned_char(2), f_unsigned_char(0));
  printf("%d %d %d\n", f_short(1), f_short(-7), f_short(2));
  printf("%d %d %d\n", f_unsigned_short(1), f_unsigned_short(2), f_unsigned_short(0));
  printf("%d %d %d\n", f_int(1), f_int(-7), f_int(2));
  printf("%d\n", f_no_alias());
  return 0;
}
