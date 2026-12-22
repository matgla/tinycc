#include <stdio.h>

static int k = 5;
static inline int f(int x) { return x + k; }
int fa(int x) __attribute__((alias("f")));
__attribute__((noinline)) static int tail_a(int x) { return f(x) + fa(x) * 2; }

int main(void)
{
  printf("%d\n", tail_a(3));
  printf("%d\n", fa(4));
  return 0;
}
