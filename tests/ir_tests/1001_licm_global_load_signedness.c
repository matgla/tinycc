/* docs/bugs/licm-global-load-merges-signedness.md:
 * LICM's global-load hoist keyed candidates by symbol/addend/btype only, so a
 * signed and an unsigned read of the same global bytes shared one temp and the
 * second read was extended the wrong way. */
#include <stdio.h>

union { short s; unsigned short u; } g = { -7 };
signed char c = -1;

__attribute__((noinline)) int f(int n) { int a = 0, i = 0; do { a += g.u / 3; a += (g.s < 0) * 100000; i++; } while (i < n); return a; }

__attribute__((noinline)) int fc(int n) { int a = 0, i = 0; do { a += *(unsigned char *)&c / 3; a += (c < 0) * 1000; i++; } while (i < n); return a; }

/* Same signedness and type: both reads must still share the hoisted temp. */
__attribute__((noinline)) int f_same(int n) { int a = 0, i = 0; do { a += g.u / 3; a += g.u / 7; i++; } while (i < n); return a; }

int main(void) { printf("%d %d %d\n", f(3), fc(3), f_same(3)); return 0; }