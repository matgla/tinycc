/* __builtin_return(__builtin_apply(...)) with nothing between the block's
 * store and the return: the return reads the result slot itself (on LP64
 * there is no load in between), and ra:dead_frame_store took the store for
 * dead on the straight line to the return -- the function returned garbage.
 * Integer and pointer arguments only (ARM's apply restores r0-r3). */
#include <stdio.h>
__attribute__((noinline)) const char *ptr_target(const char *s, int n) { return s + n; }
__attribute__((noinline)) const char *ptr_relay(const char *s, int n)
{
  __builtin_return(__builtin_apply((void (*)())ptr_target, __builtin_apply_args(), 16));
}
__attribute__((noinline)) long long_target(long a, long b, int c) { return a * 100 + b * 10 + c; }
__attribute__((noinline)) long long_relay(long a, long b, int c)
{
  void *args = __builtin_apply_args();
  __builtin_return(__builtin_apply((void (*)())long_target, args, 16));
}
int main(void)
{
  printf("%s %ld\n", ptr_relay("hello world", 6), long_relay(1, 2, 3));
  return 0;
}
