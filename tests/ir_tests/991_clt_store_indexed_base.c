#include <stdio.h>
#include <string.h>
struct P { int x, y; short z; char w[3]; };
__attribute__((noinline)) int g(int i) {
  int t[16] = {0};
  t[2] = 5;
  return t[i & 15] + t[(i + 1) & 15];
}
__attribute__((noinline)) int h(int i, int x) {
  int t[16] = {0};
  t[2] = 5;
  memset(&t[4], 1, 8);
  return t[i & 15] + x;
}
__attribute__((noinline)) int f3(int i) {
  int t[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  memset(t + (i & 3), 9, 4);
  return t[i & 7] + t[0];
}
__attribute__((noinline)) int n7(int c) {
  struct P p = {1, 2, 3, {4, 5, 6}};
  int s = p.y;
  if (c) memset(&p, 0, sizeof p);
  return s * 100 + p.y;
}
int main(void) {
  for (int i = 0; i < 16; i++) printf("%d %d\n", g(i), h(i, 1));
  for (int i = 0; i < 4; i++) printf("%d\n", f3(i));
  printf("%d\n", n7(1));
  printf("%d\n", n7(0));
  return 0;
}
