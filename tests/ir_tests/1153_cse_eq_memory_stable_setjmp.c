#include <stdio.h>
static void *jb[8];
int g = 4;
int g_add = 4;
int g_direct = 4;
__attribute__((noinline)) void jump(void) { __builtin_longjmp(jb, 1); }
__attribute__((noinline)) int f(void)
{
  volatile int n = 0;
  int a = g ^ 5;
  __builtin_setjmp(jb);
  int b = g ^ 5;
  if (a != b) return 100 + n;
  if (n++ < 2) { g += 8; jump(); }
  return n;
}
__attribute__((noinline)) int f_add(void)
{
  volatile int n = 0;
  int a = g_add + 5;
  __builtin_setjmp(jb);
  int b = g_add + 5;
  if (a != b) return 100 + n;
  if (n++ < 2) { g_add += 8; jump(); }
  return n;
}
__attribute__((noinline)) int f_direct(void)
{
  volatile int n = 0;
  int a = g_direct;
  __builtin_setjmp(jb);
  int b = g_direct;
  if (a != b) return 100 + n;
  if (n++ < 2) { g_direct += 8; jump(); }
  return n;
}
int main(void) { printf("%d %d %d\n", f(), f_add(), f_direct()); return 0; }
