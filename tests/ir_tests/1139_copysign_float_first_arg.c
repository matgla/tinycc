#include <stdio.h>
__attribute__((noinline)) int sz(float a, double b) { return (int)sizeof(__builtin_copysign(a, b)); }
__attribute__((noinline)) int szf(float a, double b) { return (int)sizeof(__builtin_copysignf(a, b)); }
__attribute__((noinline)) int szd(double a, double b) { return (int)sizeof(__builtin_copysign(a, b)); }
__attribute__((noinline)) int szfd(double a, double b) { return (int)sizeof(__builtin_copysignf(a, b)); }
__attribute__((noinline)) double mul(float a, double s, float b) { return __builtin_copysign(a, s) * b; }
__attribute__((noinline)) double mulc(float b) { return __builtin_copysign(1.1f, -1.0) * b; }
__attribute__((noinline)) double mul2(float a, float s, float b) { return __builtin_copysign(a, s) * b; }
__attribute__((noinline)) double mulf(float a, double s, float b) { return __builtin_copysignf(a, s) * b; }
__attribute__((noinline)) double signonly(float a) { return __builtin_copysign(2.5, a); }
int main(void) {
  printf("%d\n", sz(1.0f, 2.0));
  printf("%d\n", szf(1.0f, 2.0));
  printf("%d\n", szd(1.0, 2.0));
  printf("%d\n", szfd(1.0, 2.0));
  printf("%.17g\n", mul(1.1f, -1.0, 3.3f));
  printf("%.17g\n", mulc(3.3f));
  printf("%.17g\n", mul2(1.1f, -1.0f, 3.3f));
  printf("%.17g\n", mulf(1.1f, -1.0, 3.3f));
  printf("%.17g\n", signonly(-1.0f));
  return 0;
}
