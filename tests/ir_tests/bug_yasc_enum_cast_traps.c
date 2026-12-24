/* yasc cast<enum>: a source value no enumerator is, though its bits are one's:
 * a 64-bit value whose low word is, and ~0u against a negative enumerator */
#pragma yasc
#include <stdio.h>
enum E { A = -1, B = 0, C = 2 };
__attribute__((noinline)) static int f(unsigned v) { return cast<enum(enum E)>(v); }
int main(void)
{
  @discard(printf("start\n"));
  @discard(fflush(stdout));
  @discard(printf("%d\n", f(~0u)));
  return 0;
}
