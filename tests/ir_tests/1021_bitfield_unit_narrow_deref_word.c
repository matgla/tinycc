#include <stdint.h>
#include <stdio.h>

unsigned word = 0x11223300u;
unsigned *p = &word;

struct VolPtr {
  unsigned * volatile vp;
};
struct VolPtr sv = { &word };

__attribute__((noinline)) void f0(unsigned x)
{
  p = (unsigned *)(uintptr_t)((*p & ~255u) | (x & 255u));
}

__attribute__((noinline)) void f1(unsigned x)
{
  p = (unsigned *)(uintptr_t)((*p & ~0xff00u) | ((x & 255u) << 8));
}

__attribute__((noinline)) void f3(unsigned x)
{
  p = (unsigned *)(uintptr_t)((*p & ~0xff000000u) | ((x & 255u) << 24));
}

__attribute__((noinline)) void fvol(unsigned x)
{
  sv.vp = (unsigned *)(uintptr_t)((*sv.vp & ~255u) | (x & 255u));
}

int main(void)
{
  f0(0x44);
  printf("%08x\n", (unsigned)(uintptr_t)p);
  p = &word;
  f1(0x55);
  printf("%08x\n", (unsigned)(uintptr_t)p);
  p = &word;
  f3(0x66);
  printf("%08x\n", (unsigned)(uintptr_t)p);
  fvol(0x77);
  printf("%08x\n", (unsigned)(uintptr_t)sv.vp);
  return 0;
}
