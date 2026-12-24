#include <stdio.h>

/* 1. switch-case-sign-of-unpromoted-type */
__attribute__((noinline)) static int sw_uchar(unsigned char c) {
  switch (c) {
  case 1: return 11;
  case 3: return 13;
  case 5: return 15;
  case -70: return 1;
  case -60: return 2;
  case -50: return 3;
  case -40: return 4;
  case -30: return 5;
  case -20: return 6;
  case -10: return 7;
  }
  return -1;
}

__attribute__((noinline)) static int sw_ushort_range(unsigned short c) {
  switch (c) {
  case -5 ... 1: return 1;
  case 2 ... 3: return 2;
  case 7 ... 200: return 3;
  case -9 ... -8: return 4;
  }
  return -1;
}

/* 2. switch-empty-case-range-loses-cases */
__attribute__((noinline)) static int sw_empty_bin(int x) {
  switch (x) {
  case 1: return 11; case 3: return 13; case 5: return 15; case 7: return 17;
  case 9: return 19;
  case 20 ... 0: return 99;
  case 30: return 30; case 32: return 32; case 34: return 34; case 36: return 36;
  }
  return -1;
}

__attribute__((noinline)) static int sw_empty_merge(int x) {
  switch (x) {
  case 4:
  case 5 ... 2:
    return 1;
  case 10: return 2;
  }
  return -1;
}

/* 3. switch-head-moves-asm-goto-label */
static int sh_g, sh_h;
__attribute__((noinline)) static int sw_asm_goto(int x) {
  sh_g = 1;
#ifdef __arm__
  __asm__ goto("cmp %0, #7\n\tbeq.w %l[L]" : : "r"(x) : "cc" : L);
#else
  if (x == 7) goto L;
#endif
  sh_g = 10;
  sh_h = 20;
L:
  switch (x) {
  case 0: sh_g += 100; sh_h = sh_g; break;
  case 1: sh_g += 200; sh_h = sh_g; break;
  case 7: sh_g += 300; sh_h = sh_g; break;
  case 900: sh_g += 400; sh_h = sh_g; break;
  }
  return sh_g + sh_h;
}

int main(void) {
  printf("uc=%d %d %d %d\n", sw_uchar(1), sw_uchar(3), sw_uchar(5), sw_uchar(0));
  printf("us=%d %d %d %d\n", sw_ushort_range(0), sw_ushort_range(1), sw_ushort_range(2), sw_ushort_range(10));
  printf("emp=%d %d %d %d %d\n", sw_empty_bin(1), sw_empty_bin(9), sw_empty_bin(15), sw_empty_merge(4), sw_empty_merge(10));
  printf("ag=%d %d %d %d\n", sw_asm_goto(0), sw_asm_goto(1), sw_asm_goto(7), sw_asm_goto(5));
  return 0;
}
