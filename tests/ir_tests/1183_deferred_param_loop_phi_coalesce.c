#include <stdio.h>

__attribute__((noinline)) int h(int a, int b) { return a * 31 + b; }

__attribute__((noinline)) int f_original(int n) {
  int i = 0, s = 0;
  for (; i < n; ) {
    int old = i;
    s += h(old, (i = i + 2, i * 3));
  }
  return s + i;
}

__attribute__((noinline)) int f_sideeffect(int n) {
  int i = 0, s = 0;
  for (; i < n; ) {
    int old = i;
    s += h(old, (i = i + 2, 0));
  }
  return s + i;
}

__attribute__((noinline)) int f_assignarg(int n) {
  int i = 0, s = 0;
  for (; i < n; ) {
    int old = i;
    s += h(old, (i = i + 2));
  }
  return s + i;
}

int main(void) {
  int a = f_original(5), b = f_original(0), c = f_original(8);
  int d = f_sideeffect(5), e = f_sideeffect(0), f = f_sideeffect(8);
  int g = f_assignarg(5), h0 = f_assignarg(0), i = f_assignarg(8);
  printf("%d %d %d %d %d %d %d %d %d\n", a, b, c, d, e, f, g, h0, i);
  return 0;
}
