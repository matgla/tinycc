// Inline asm memory operands naming file-scope objects directly.
// A direct "m" operand must not become a PC12 load of the object itself:
// the object can be more than 4 KB from the instruction after linking.
#include <stdio.h>

int gs = 7;
struct { int a, b; } g_struct = { 1, 2 };

#if defined(__arm__)
#define RD(r, m) __asm__("ldr %0, %1" : "=r"(r) : "m"(m))
#else
#define RD(r, m) __asm__("movl %1, %0" : "=r"(r) : "m"(m))
#endif

__attribute__((noinline)) int read_global(void)
{
  int r;
  RD(r, gs);
  return r;
}

__attribute__((noinline)) int read_global_member(void)
{
  int r;
  RD(r, g_struct.b);
  return r;
}

int main(void)
{
  printf("%d %d\n", read_global(), read_global_member());
  return 0;
}
