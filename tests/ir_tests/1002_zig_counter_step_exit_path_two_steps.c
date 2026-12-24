/* docs/bugs/zig-counter-step-skipped-on-exit-path.md, second program and the
 * neighbouring case the fix must keep.
 *
 * f: two steps in the chain (x = a; y = x), limit 7, y read through gp.  The
 * step `y = x` moved behind the exit test, so its last write was lost: 7 6 21
 * at -O2/-Os instead of 7 7 21.
 *
 * keep: the same loop shape where the value step's copy is not address-taken
 * and is not read after the loop, directly or through a pointer -- the
 * rewrite must still leave the program correct. */
#include <stdio.h>

int sum;
int *gp;
void __attribute__((noinline)) reg(int *p) { gp = p; }
void __attribute__((noinline)) use(int v) { sum += v; }

void __attribute__((noinline)) f(int *out, int x)
{
  int a, b, y;
  reg(&y);
  b = 0;
  *out = 7;
  while (1) {
    a = b;
    x = a;
    y = x;
    if (!(y < 7)) break;
    use(a);
    a = a + 1;
    b = a;
  }
  out[1] = *gp;
}

/* c = a stays a private copy: sum = 0+1+2+3+4 = 10, out = 7 0. */
void __attribute__((noinline)) keep(int *out)
{
  int a, b, c;
  b = 0;
  *out = 7;
  while (1) {
    a = b;
    c = a;
    if (!(c < 5)) break;
    use(a);
    a = a + 1;
    b = a;
  }
  out[1] = 0;
}

int main(void)
{
  int out[2] = {0, 0};
  f(out, -1);
  printf("%d %d %d\n", out[0], out[1], sum);
  sum = 0;
  keep(out);
  printf("%d %d %d\n", out[0], out[1], sum);
  return 0;
}