#include <stdio.h>

__attribute__((noinline)) int f_cd_or(int x) {
  return __builtin_complex(1.0, 0.0) || x;
}

__attribute__((noinline)) int f_ci_and(int x) {
  return (2 + 0i) && x;
}

__attribute__((noinline)) int f_ci_cond(int *side) {
  return (2 + 0i) ? (*side += 1, 10) : (*side += 100, 20);
}

__attribute__((noinline)) int f_bool(void) {
  int a = (_Bool)__builtin_complex(1.0, 0.0);
  int b = (_Bool)__builtin_complex(1.0f, 0.0f);
  int c = (_Bool)(2 + 0i);
  int d = (_Bool)(0 + 1i);
  return a * 1 + b * 2 + c * 4 + d * 8;
}

__attribute__((noinline)) int f_extra(void) {
  int r = 0;
  r += (_Bool)__builtin_complex(0.0, 1.0) * 1;
  r += (_Bool)__builtin_complex(0.0f, 1.0f) * 2;
  r += (_Bool)__builtin_complex(0.0, 0.0) * 4;
  r += (_Bool)__builtin_complex(-1.5, 0.0) * 8;
  r += (_Bool)(0 + 0i) * 16;
  r += (_Bool)(-3 + 0i) * 32;
  r += (_Bool)(1 + 1i) * 64;
  r += (__builtin_complex(0.0, 1.0) || 0) * 128;
  r += (__builtin_complex(0.0, 0.0) || 0) * 256;
  r += ((0 + 1i) && 1) * 512;
  r += ((0 + 0i) && 1) * 1024;
  r += ((0 + 1i) ? 1 : 0) * 2048;
  r += ((0 + 0i) ? 1 : 0) * 4096;
  /* Non-bool casts keep the real part only. */
  r += (int)(2 + 5i) * 8192;
  r += (int)(0 + 5i) * 16384;
  return r;
}

int main(void) {
  int s = 0;
  int r3 = f_ci_cond(&s);
  printf("%d %d %d %d %d %d\n", f_cd_or(0), f_ci_and(1), r3, s, f_bool(), f_extra());
  return 0;
}
