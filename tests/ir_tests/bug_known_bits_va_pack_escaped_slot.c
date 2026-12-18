/* known_bits kept arr[1] = 6 across vs(f, arr), a call that writes arr[1]: the
 * address reached the call through an always_inline __builtin_va_arg_pack
 * forwarder, and the escape check did not see it (-O1 up; found by the IR
 * interpreter on bug_va_arg_pack_forwarding_shapes.c). */
#include <stdio.h>
#include <stdarg.h>
__attribute__((noinline)) int vs(const char *f, ...)
{
  va_list ap;
  va_start(ap, f);
  int *q = va_arg(ap, int *);
  q[1] = 42;
  va_end(ap);
  return 1;
}
static inline __attribute__((always_inline)) int w(const char *f, ...) { return vs(f, __builtin_va_arg_pack()); }
static inline __attribute__((always_inline)) int wfp(FILE *fp, const char *f, ...) { return fprintf(fp, f, __builtin_va_arg_pack()); }
int main(void)
{
  int arr[2] = { 4, 6 };
  int x = 9;
  printf("%d\n", w("a", arr));
  wfp(stdout, "%d-%d\n", x, arr[1]);
  return 0;
}
