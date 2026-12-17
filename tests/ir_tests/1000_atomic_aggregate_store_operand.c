/* docs/bugs/atomic-aggregate-operand-not-passed-as-integer.md:
 * a struct or _Complex value operand of __atomic_store is passed to the
 * helper by its C type instead of as the unsigned integer of the size, so
 * the helper reads the wrong registers / half of the value.
 * Case 1 is the report's own reproducer (abi8.c), unchanged: an 8-byte
 * struct of alignment-4 members goes in r1:r2 instead of r2:r3.
 * Cases 2-3 keep neighbouring shapes the fix must preserve: a 4-byte struct
 * store (inline STL) and a _Complex short store. */
#include <stdio.h>

struct pair { int a, b; };
#ifdef __TINYC__
void __atomic_store_8(void *p, unsigned long long v, int m) { (void)m; *(unsigned long long *)p = v; }
#else
#define __atomic_store(p, v, m) ((void)(*(p) = *(v)))
#endif
static union { struct pair s; unsigned long long align; } g;
__attribute__((noinline)) void st(struct pair *p, struct pair *v) { __atomic_store(p, v, __ATOMIC_SEQ_CST); }

struct shorts { short a, b; };
static union { struct shorts s; int align; } g4;
__attribute__((noinline)) void st4(struct shorts *p, struct shorts *v) { __atomic_store(p, v, __ATOMIC_SEQ_CST); }

static _Complex short c4 __attribute__((aligned(4)));
__attribute__((noinline)) void stc(_Complex short *p, _Complex short *v)
{
  __atomic_store(p, v, __ATOMIC_SEQ_CST);
}

int main(void)
{
  struct pair v = {11, 22};
  st(&g.s, &v);
  printf("%d %d\n", g.s.a, g.s.b);

  struct shorts v4 = {3, 4};
  st4(&g4.s, &v4);
  printf("%d %d\n", g4.s.a, g4.s.b);

  _Complex short cv;
  cv = 5;
  __imag__(cv) = 6;
  stc(&c4, &cv);
  printf("%d %d\n", (int)c4, (int)__imag__(c4));
  return 0;
}