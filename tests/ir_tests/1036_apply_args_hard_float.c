#include <stdio.h>

__attribute__((noinline)) static int callee(float a, float b)
{
  return (int)(a * 100.0f + b);
}

__attribute__((noinline)) static int callee3(double a, float b, int k)
{
  return (int)a * 100 + (int)b * 10 + k;
}

volatile float vf = 7.0f;
volatile float vs;

__attribute__((noinline)) static int fwd2(float a, float b)
{
  void *args = __builtin_apply_args();
  float x = vf, y = vf;
  vs = (x + 1.0f) * (y + 2.0f);
  (void)a;
  (void)b;
  __builtin_return(__builtin_apply((void (*)())callee, args, 16));
}

__attribute__((noinline)) static int fwd3(double a, float b, int k)
{
  void *args = __builtin_apply_args();
  float x = vf, y = vf;
  vs = (x + 3.0f) * (y + 4.0f);
  (void)a;
  (void)b;
  (void)k;
  __builtin_return(__builtin_apply((void (*)())callee3, args, 16));
}

int main(void)
{
  printf("%d %d\n", fwd2(3.0f, 4.0f), fwd3(1.0, 2.0f, 5));
  return 0;
}
