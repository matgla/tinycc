#include <stdio.h>

__attribute__((noinline)) static int f(int x)
{
  return x + 1;
}

int main(void)
{
  printf("%d\n", f(41));
  return 0;
}
