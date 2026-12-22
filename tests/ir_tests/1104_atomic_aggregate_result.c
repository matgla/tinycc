/* docs/bugs/atomic-aggregate-result-left-in-register.md:
 * __atomic_load / __atomic_exchange of a struct or _Complex short returned
 * a broken value: the helper / inline load left the bits in a register
 * typed as the struct (or _Complex short), and the final store treated
 * that register value as the struct's address, or dropped the imaginary
 * half.  Covers 4-byte, 2-byte, 1-byte and char-array structs, ordered
 * (helper) and relaxed (inline) loads, exchange, and _Complex short. */
#include <stdio.h>

struct __attribute__((aligned(4))) S4 { short a, b; };
static struct S4 g4 = {3, 4};

__attribute__((noinline)) void load4_seq(struct S4 *p, struct S4 *r)
{
  __atomic_load(p, r, __ATOMIC_SEQ_CST);
}
__attribute__((noinline)) void load4_relaxed(struct S4 *p, struct S4 *r)
{
  __atomic_load(p, r, __ATOMIC_RELAXED);
}
__attribute__((noinline)) void load4_acquire(struct S4 *p, struct S4 *r)
{
  __atomic_load(p, r, __ATOMIC_ACQUIRE);
}
__attribute__((noinline)) void exch4(struct S4 *p, struct S4 *v, struct S4 *r)
{
  __atomic_exchange(p, v, r, __ATOMIC_SEQ_CST);
}

struct S2 { short a, b; };
static struct S2 g2 = {8, 9};
__attribute__((noinline)) void load2_relaxed(struct S2 *p, struct S2 *r)
{
  __atomic_load(p, r, __ATOMIC_RELAXED);
}
__attribute__((noinline)) void load2_acquire(struct S2 *p, struct S2 *r)
{
  __atomic_load(p, r, __ATOMIC_ACQUIRE);
}

struct S1 { signed char c; };
static struct S1 g1 = {7};
__attribute__((noinline)) void load1_relaxed(struct S1 *p, struct S1 *r)
{
  __atomic_load(p, r, __ATOMIC_RELAXED);
}
__attribute__((noinline)) void load1_seq(struct S1 *p, struct S1 *r)
{
  __atomic_load(p, r, __ATOMIC_SEQ_CST);
}

struct C4 { signed char c[4]; };
static struct C4 gC = {1, 2, 3, 4};
__attribute__((noinline)) void loadC_relaxed(struct C4 *p, struct C4 *r)
{
  __atomic_load(p, r, __ATOMIC_RELAXED);
}
__attribute__((noinline)) void loadC_seq(struct C4 *p, struct C4 *r)
{
  __atomic_load(p, r, __ATOMIC_SEQ_CST);
}

static _Complex short cg __attribute__((aligned(4))) = 5 + 6i;
__attribute__((noinline)) void loadc_seq(_Complex short *p, _Complex short *r)
{
  __atomic_load(p, r, __ATOMIC_SEQ_CST);
}
__attribute__((noinline)) void loadc_relaxed(_Complex short *p, _Complex short *r)
{
  __atomic_load(p, r, __ATOMIC_RELAXED);
}
__attribute__((noinline)) void exchc_seq(_Complex short *p, _Complex short *v, _Complex short *r)
{
  __atomic_exchange(p, v, r, __ATOMIC_SEQ_CST);
}

int main(void)
{
  struct S4 r = {0, 0};
  load4_seq(&g4, &r);
  printf("%d %d\n", r.a, r.b);

  r.a = 0;
  r.b = 0;
  load4_relaxed(&g4, &r);
  printf("%d %d\n", r.a, r.b);

  r.a = 0;
  r.b = 0;
  load4_acquire(&g4, &r);
  printf("%d %d\n", r.a, r.b);

  struct S4 v = {5, 6};
  struct S4 old = {0, 0};
  exch4(&g4, &v, &old);
  printf("%d %d %d %d\n", old.a, old.b, g4.a, g4.b);

  struct S2 r2 = {0, 0};
  load2_relaxed(&g2, &r2);
  printf("%d %d\n", r2.a, r2.b);

  r2.a = 0;
  r2.b = 0;
  load2_acquire(&g2, &r2);
  printf("%d %d\n", r2.a, r2.b);

  struct S1 r1 = {0};
  load1_relaxed(&g1, &r1);
  printf("%d\n", r1.c);
  r1.c = 0;
  load1_seq(&g1, &r1);
  printf("%d\n", r1.c);

  struct C4 rc = {0, 0, 0, 0};
  loadC_relaxed(&gC, &rc);
  printf("%d %d %d %d\n", rc.c[0], rc.c[1], rc.c[2], rc.c[3]);
  rc.c[0] = rc.c[1] = rc.c[2] = rc.c[3] = 0;
  loadC_seq(&gC, &rc);
  printf("%d %d %d %d\n", rc.c[0], rc.c[1], rc.c[2], rc.c[3]);

  _Complex short rcx;
  loadc_seq(&cg, &rcx);
  printf("%d %d\n", (int)rcx, (int)__imag__(rcx));
  loadc_relaxed(&cg, &rcx);
  printf("%d %d\n", (int)rcx, (int)__imag__(rcx));

  _Complex short vc = 7 + 8i;
  _Complex short oldc;
  exchc_seq(&cg, &vc, &oldc);
  printf("%d %d %d %d\n", (int)oldc, (int)__imag__(oldc), (int)cg, (int)__imag__(cg));
  return 0;
}
