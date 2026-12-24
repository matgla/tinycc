/* yasc: the terminator check of `d[i] = s[0]`, both [:0], is made */
#pragma yasc
#include <stdio.h>
__attribute__((noinline)) static void put([:0]char d, [:0]const char dummy, [:0]char s, unsigned i) { d[i] = s[0]; }
int main(void)
{
  char a[] = "ab";
  char b[] = "xy";
  @discard(printf("go\n"));
  @discard(fflush(stdout));
  put(a[0:2:0], "q", b[0:2:0], 2);
  @discard(printf("%d\n", a[2]));
  return 0;
}
