#include <stdio.h>

/* ssa:decrement_to_zero must not truncate a 64-bit loop limit to 32 bits:
 * for (i = 0; i < 4294967301LL; ++i) with a long long counter, dtz_try_region
 * reads the back-edge limit through an int and writes the countdown init as
 * an INT32 immediate, so the rewritten loop starts at 4294967301 & 0xffffffff
 * = 5 and ends after 5 trips (docs/bugs/dtz-limit-truncated-to-int32.md). */

volatile int g;
__attribute__((noinline)) int h(int x) { return x + 1; }

/* The report's reproducer: wrong at -O1, -O2 and -Os (5 instead of 2001). */
__attribute__((noinline)) int f(void) {
  long long i;
  int s = 0;
  for (i = 0; i < 4294967301LL; ++i) { s += h(0); g++; if (s > 2000) break; }
  return s;
}

/* A 64-bit counter whose limit fits in an int32: the countdown rewrite stays
 * correct there (and must keep firing); the fix must not widen its reach. */
__attribute__((noinline)) int f2(void) {
  long long i;
  int s = 0;
  for (i = 0; i < 3000LL; ++i) { s += h(0); g++; }
  return s;
}

/* The same over-INT32_MAX limit with an int counter, which promotes to 64
 * bits for the compare: the pass does not fire, right at every level. */
__attribute__((noinline)) int f3(void) {
  int i;
  int s = 0;
  for (i = 0; i < 4294967301LL; ++i) { s += h(0); g++; if (s > 2000) break; }
  return s;
}

/* Boundary: the limit is exactly INT32_MAX, still representable as int32. */
__attribute__((noinline)) int f4(void) {
  long long i;
  int s = 0;
  for (i = 0; i < 2147483647LL; ++i) { s += h(0); g++; if (s > 2000) break; }
  return s;
}

int main(void) {
  int a = f();
  int b = f2();
  int c = f3();
  int d = f4();
  printf("%d %d %d %d\n", a, b, c, d);
  return 0;
}