/* docs/bugs/zig-counter-step-skipped-on-exit-path.md: canonicalize_zig_counter
 * moves the value steps behind the loop's exit test, so a step whose write is
 * still read after the loop loses it.  The "nothing reads them after the loop"
 * scan only looks for instructions that name the vreg; `out[1] = *gp` reads x
 * through the pointer reg() stored, so the step `x = a` moved behind the test
 * and the last write was lost: 7 9 45 at -O2/-Os instead of 7 10 45.
 *
 * The report's reproducer, unchanged. */
#include <stdio.h>
int sum;
int *gp;
void __attribute__((noinline)) reg(int *p) { gp = p; }
void __attribute__((noinline)) use(int v) { sum += v; }
void __attribute__((noinline)) f(int *out, int x)
{
  int a, b;
  reg(&x);
  b = 0;
  *out = 7;
  while (1) {
    a = b;
    x = a;
    if (!(x < 10)) break;
    use(a);
    a = a + 1;
    b = a;
  }
  out[1] = *gp;
}
int main(void) { int out[2] = {0, 0}; f(out, -1); printf("%d %d %d\n", out[0], out[1], sum); return 0; }