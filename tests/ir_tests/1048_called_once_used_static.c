#include <stdio.h>

static __attribute__((used)) int used_helper(int x)
{
  return x + 7;
}

extern int by_asm_name(int);
#ifdef __arm__
__asm__(".global by_asm_name\n.thumb_set by_asm_name, used_helper\n");
#else
__asm__(".global by_asm_name\n.set by_asm_name, used_helper\n");
#endif

__attribute__((noinline)) int run_once(int a)
{
  return used_helper(a);
}

int main(void)
{
  printf("%d %d\n", run_once(1), by_asm_name(2));
  return 0;
}
