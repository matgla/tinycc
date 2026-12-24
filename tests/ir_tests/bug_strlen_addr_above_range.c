/* docs/bugs: strlen-fold-ignores-frame-addr-above-range */
#include <stdio.h>
#include <string.h>
__attribute__((noinline)) void fill(char *p, int v) { p[-5] = (char)v; }
__attribute__((noinline)) int f(int n)
{
  char buf[16];
  int t = 0;
  buf[2] = 'a'; buf[3] = 'b'; buf[4] = 0;
  for (int i = 0; i < n; i++)
  {
    t += (int)strlen(buf + 2);
    fill(buf + 8, i == 0 ? 0 : 'c');
  }
  return t;
}

__attribute__((noinline)) int g(int n) {
  char buf[16]; int t = 0; char *q = buf + 8;
  buf[2] = 'a'; buf[3] = 'b'; buf[4] = 0;
  for (int i = 0; i < n; i++) { t += (int)strlen(buf + 2); q[-5] = i == 0 ? 0 : 'c'; }
  return t;
}
__attribute__((noinline)) int h(int n) {
  char buf[16]; int t = 0; char other[8];
  buf[2] = 'a'; buf[3] = 'b'; buf[4] = 0; other[0] = 0;
  for (int i = 0; i < n; i++) { t += (int)strlen(buf + 2); fill(buf + 16, 0); fill(other + 7, 'q'); }
  return t;
}
int main(void) { printf("%d %d %d\n", f(3), g(3), h(3)); return 0; }
