#include <stdio.h>
int big[40000];
__attribute__((noinline)) int far_elem(void)
{
  int r;
  asm("ldr %0, %1" : "=r"(r) : "m"(big[39999]));
  return r;
}
int main(void){ big[39999] = 42; printf("%d\n", far_elem()); return 0; }
