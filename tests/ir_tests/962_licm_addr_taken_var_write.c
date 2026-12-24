/* ra:licm hoisted `*p` out of a loop that wrote the local p points to:
 * a write to an address-taken VAR did not count as a memory write. */
#include <stdio.h>

__attribute__((noinline)) int two_per_trip(int n)
{
  int a = 1, b = 2, s = 0;
  int *p, *q, *d;
  int *volatile vp = &b;
  p = &a;
  int i = 0;
  for (; i + 2 <= n; i += 2) { q = p; s += *q; a++; q = p; s += *q; a++; }
  for (; i < n; i++) { q = p; s += *q; a++; }
  d = vp;
  (void)d;
  return s;
}

__attribute__((noinline)) int through_ptr(int n)
{
  int a = 3, s = 0;
  int *p = &a;
  for (int i = 0; i < n; i++) { s += *p; a += 2; s += *p; a -= 1; }
  return s * 100 + a;
}

int main(void)
{
  printf("%d %d %d\n", two_per_trip(0), two_per_trip(4), two_per_trip(7));
  printf("%d %d\n", through_ptr(0), through_ptr(5));
  return 0;
}
