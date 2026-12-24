#include <stdint.h>
#include <stdio.h>

unsigned arr[128] __attribute__((aligned(1024)));
unsigned g;

__attribute__((noinline)) void f(unsigned x, int i)
{
  ((unsigned *)(uintptr_t)(g = (g & ~255u) | ((((g << 24) >> 24) + x) & 255u)))[i] = 77;
}

int main(void)
{
  g = (unsigned)(uintptr_t)arr;
  f(8, 3);
  printf("%u %u\n", arr[5], g - (unsigned)(uintptr_t)arr);
  return 0;
}
