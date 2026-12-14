/* A call through a nested function's trampoline leaves r10 (callee-saved) to
 * the caller, whoever compiled it: the static chain travels in ip and the
 * nested function moves it to r10 after its own push. */
#include <stdio.h>

/* A caller that keeps a value in r10 across the call, as a library's qsort
 * may: returns what r10 holds afterwards. */
__attribute__((naked)) static unsigned call_keeping_r10(int (*f)(int), int arg)
{
  __asm__("push {r10, lr}\n"
          "movs r2, #90\n"
          "mov r10, r2\n"
          "mov r2, r0\n"
          "mov r0, r1\n"
          "blx r2\n"
          "mov r0, r10\n"
          "pop {r10, pc}\n");
}

__attribute__((noinline)) static int run(int base)
{
  int seen = 0;
  int add(int v)
  {
    int twice(void) { return 2 * (v + base); }
    seen = twice();
    return seen;
  }
  unsigned kept = call_keeping_r10(add, 3);
  printf("%u %d\n", kept, seen);
  return add(1);
}

int main(void)
{
  printf("%d\n", run(5));
  return 0;
}
