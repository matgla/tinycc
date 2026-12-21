#include <stdio.h>

__attribute__((noinline)) int sum(int a, int b, int c, int d)
{
  return a + b * 10 + c * 100 + d * 1000;
}

/* The nested function is defined but never called: compiling it in
 * finalize_nested_functions must not lose the parent's apply-args
 * state.  The same shape with the nested definition before
 * __builtin_apply_args() covers the other ordering. */
__attribute__((noinline)) int fwd_nested_after(int a, int b, int c, int d)
{
  void *args = __builtin_apply_args();
  __attribute__((noinline)) int twice(int v) { return v * 2; }
  (void)twice;
  __builtin_return(__builtin_apply((void (*)())sum, args, 16));
}

__attribute__((noinline)) int fwd_nested_before(int a, int b, int c, int d)
{
  __attribute__((noinline)) int twice(int v) { return v * 2; }
  (void)twice;
  void *args = __builtin_apply_args();
  __builtin_return(__builtin_apply((void (*)())sum, args, 16));
}

__attribute__((noinline)) int fwd_no_nested(int a, int b, int c, int d)
{
  void *args = __builtin_apply_args();
  __builtin_return(__builtin_apply((void (*)())sum, args, 16));
}

int main(void)
{
  printf("%d %d %d\n", fwd_nested_after(1, 2, 3, 4), fwd_nested_before(5, 6, 7, 8),
         fwd_no_nested(1, 2, 3, 4));
  return 0;
}
