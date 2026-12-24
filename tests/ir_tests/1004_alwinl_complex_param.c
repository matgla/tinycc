/* An always_inline expansion must not bind a _Complex (or vector) parameter
 * or return value: the expansion's parameter-binding store writes only the
 * first component, so the body reads unwritten frame slots.  The auto-inliner
 * refuses such signatures (auto_inline_sig_ok / called_once_body_ok), the
 * force_always_inline branch did not.  docs/bugs/always-inline-complex-param-
 * loses-imaginary-part.md.  g5/g6/g7 are the report's reproducer, unchanged;
 * g8/g9 are neighbours: a vector parameter (same missing check) and a scalar
 * always_inline function that must keep expanding. */
#include <stdio.h>

struct C { int pad; _Complex int ci; _Complex float cf; };

typedef int V4 __attribute__((vector_size(16)));

static inline __attribute__((always_inline)) _Complex int idci(_Complex int v) { return v; }
static inline __attribute__((always_inline)) _Complex float idcf(_Complex float v) { return v; }
static _Complex int idci2(_Complex int v) { return v; }

__attribute__((noinline)) _Complex int g5(struct C *p) { return idci(p->ci); }
__attribute__((noinline)) _Complex int g6(struct C *p) { return idci2(p->ci); }
__attribute__((noinline)) _Complex float g7(struct C *p) { return idcf(p->cf); }

static inline __attribute__((always_inline)) V4 addv(V4 a, V4 b) { return a + b; }
static inline __attribute__((always_inline)) int addi(int a, int b) { return a + b; }

__attribute__((noinline)) V4 g8(V4 a, V4 b) { return addv(a, b); }
__attribute__((noinline)) int g9(int a, int b) { return addi(a, b); }

int main(void)
{
  struct C c;
  __real__ c.ci = 7; __imag__ c.ci = 8;
  __real__ c.cf = 4.5f; __imag__ c.cf = 5.5f;
  c.pad = 1;
  { _Complex int r = g5(&c); printf("g5 %d %d\n", (int)__real__ r, (int)__imag__ r); }
  { _Complex int r = g6(&c); printf("g6 %d %d\n", (int)__real__ r, (int)__imag__ r); }
  { _Complex float r = g7(&c); printf("g7 %f %f\n", (double)__real__ r, (double)__imag__ r); }
  { V4 r = g8((V4){1, 2, 3, 4}, (V4){10, 20, 30, 40});
    printf("g8 %d %d %d %d\n", r[0], r[1], r[2], r[3]); }
  printf("g9 %d\n", g9(3, 4));
  return 0;
}