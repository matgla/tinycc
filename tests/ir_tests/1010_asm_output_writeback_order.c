/* docs/bugs/asm-outputs-written-back-in-order-clobber-each-other.md: the
 * inline-asm epilog stored every register output to its home in operand order,
 * so an output whose home is a later output's asm register overwrote that value
 * before it was saved (`mov r1, r0` for t destroyed u, which the asm had just
 * written in r1).  The write-backs are a parallel move, like the input loads. */
#include <stdio.h>

/* --- the report's reproducer, unchanged ---
 * the asm writes r0, r1, r2; the homes are the printf arguments r1, r2, r3. */
__attribute__((noinline)) void g(int a)
{
  int t, u, w;
#ifdef __arm__
  __asm__("adds %0, %3, #1\n\tmovs %1, #77\n\tmovs %2, #5" : "=r"(t), "=r"(u), "=r"(w) : "r"(a));
#else
  t = a + 1;
  u = 77;
  w = 5;
#endif
  printf("%d %d %d\n", t, u, w);
}

__attribute__((noinline)) void h(int a)
{
  int t, u, w;
#ifdef __arm__
  __asm__("adds %0, %3, #1\n\tmovs %1, #77\n\tmovs %2, #5" : "=r"(t), "=r"(u), "=r"(w) : "r"(a));
#else
  t = a + 1;
  u = 77;
  w = 5;
#endif
  printf("%d %d %d\n", w, t, u);
}

/* out/a2.c: the same asm with the outputs pre-initialised, the shape the report
 * notes as right at -O0 and wrong at -O1 and up.  It must stay right. */
__attribute__((noinline)) void g0(int a)
{
  int t = 0, u = 0, w = 0;
#ifdef __arm__
  __asm__("adds %0, %3, #1\n\tmovs %1, #77\n\tmovs %2, #5" : "=r"(t), "=r"(u), "=r"(w) : "r"(a));
#else
  t = a + 1;
  u = 77;
  w = 5;
#endif
  printf("%d %d %d\n", t, u, w);
}

/* Two outputs whose homes are each other's asm register: a swap.  No order of
 * plain movs works, so the write-back needs a temporary. */
__attribute__((noinline)) void take2(int a, int b)
{
  printf("take2 %d %d\n", a, b);
}
__attribute__((noinline)) void sw(int v)
{
  int t, u;
#ifdef __arm__
  __asm__("adds %1, %2, #1\n\tmovs %0, #7" : "=r"(t), "=r"(u) : "r"(v));
#else
  t = 7;
  u = v + 1;
#endif
  take2(u, t);
}

/* Four outputs: a longer chain, whose last value is spilled to the stack (its
 * home is not a register, so its store reads r3 but writes no register). */
__attribute__((noinline)) void chain4(int a)
{
  int p, q, r, s;
#ifdef __arm__
  __asm__("adds %0, %4, #1\n\tmovs %1, #11\n\tmovs %2, #13\n\tmovs %3, #17"
          : "=r"(p), "=r"(q), "=r"(r), "=r"(s)
          : "r"(a));
#else
  p = a + 1;
  q = 11;
  r = 13;
  s = 17;
#endif
  printf("%d %d %d %d\n", p, q, r, s);
}

/* No hazard at all: one output, and outputs that keep their own registers. */
__attribute__((noinline)) void one(int a)
{
  int t;
#ifdef __arm__
  __asm__("adds %0, %1, #2" : "=r"(t) : "r"(a));
#else
  t = a + 2;
#endif
  printf("%d\n", t);
}
/* No hazard: the homes are the very registers the asm used, so the write-back
 * must still emit nothing. */
__attribute__((noinline)) void sink2(int a, int b)
{
  printf("sink2 %d %d\n", a, b);
}
__attribute__((noinline)) void keep(int a)
{
  int t, u;
#ifdef __arm__
  __asm__("adds %0, %2, #1\n\tmovs %1, #9" : "=r"(t), "=r"(u) : "r"(a));
#else
  t = a + 1;
  u = 9;
#endif
  sink2(t, u);
}

int main(void)
{
  g(98);
  h(98);
  g0(98);
  sw(41);
  chain4(20);
  one(40);
  keep(60);
  return 0;
}
