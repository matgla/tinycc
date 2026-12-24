#include <stdio.h>

#define REGNO "4"

__attribute__((noinline)) static int f(int x)
{
#ifdef __x86_64__
  __asm__ volatile("nop" : : : "r" "cx", "me" "mory", "c" "c");
#else
  __asm__ volatile("mov r4, #0" : : : "r" REGNO, "me" "mory", "c" "c");
#endif
  return x;
}

int main(void)
{
  printf("%d\n", f(5));
  return 0;
}
