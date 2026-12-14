/*
 *  TCC IR - asm goto: an output is stored on the label edge too
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 *  docs/bugs/asm-goto-output-not-stored-on-jump-edge.md: the ASM_OUTPUT
 *  stores were emitted after the INLINE_ASM only, so a C variable written by
 *  an `asm goto` kept its old value on every path that took the asm's branch
 *  to a label.  gcc and clang store the outputs on the label edges as well.
 *
 *  f is the report's reproducer.  g keeps the fall-through path (the store
 *  must stay where it was), h the global form of the report's g2.c, k the
 *  join where one path never runs the asm, m a second label of the same asm,
 *  n a statement whose labels are only partly named with %l.
 */
#include <stdio.h>

static int G;

#ifdef __arm__
#define SETJ "mov %0, #5\n\tb %l[L]"
#define NOJUMP "mov %0, #6\n\tcmp %0, #0\n\tbeq %l[L]"
#define SETG "mov %0, #7\n\tb %l[M]"
#define JOIN "mov %0, #5\n\tb %l[J]"
#define TWOLBL "cmp %1, #0\n\tmov %0, #13\n\tbne %l[P]\n\tb %l[Q]"
#define MIXED "cmp %1, #0\n\tmov %0, #17\n\tbne %l[P2]"
#else
#define SETJ "movl $5, %0\n\tjmp %l[L]"
#define NOJUMP "movl $6, %0\n\tcmpl $0, %0\n\tje %l[L]"
#define SETG "movl $7, %0\n\tjmp %l[M]"
#define JOIN "movl $5, %0\n\tjmp %l[J]"
#define TWOLBL "cmpl $0, %1\n\tmovl $13, %0\n\tjne %l[P]\n\tjmp %l[Q]"
#define MIXED "cmpl $0, %1\n\tmovl $17, %0\n\tjne %l[P2]"
#endif

/* the report's reproducer: the asm writes x and jumps to L */
__attribute__((noinline)) int f(int a)
{
  int x = a;
  asm goto(SETJ : "=r"(x) : : : L);
  return x + 100;
L:
  return x;
}

/* the same statement whose branch is never taken: the fall-through store */
__attribute__((noinline)) int g(int a)
{
  int x = a;
  asm goto(NOJUMP : "=r"(x) : : : L);
  return x + 100;
L:
  return x;
}

/* the report's g2.c: a global output, stored on the label edge */
__attribute__((noinline)) int h(int a)
{
  G = a;
  asm goto(SETG : "=r"(G) : : : M);
  return G + 100;
M:
  return G;
}

/* the label is a join: the path that never runs the asm keeps its value */
__attribute__((noinline)) int k(int a)
{
  int x = a;
  if (a == 3)
    goto J;
  asm goto(JOIN : "=r"(x) : : : J);
  return x + 100;
J:
  return x;
}

/* two labels of one asm, both edges carrying the output */
__attribute__((noinline)) int m(int a)
{
  int x = a;
  asm goto(TWOLBL : "=r"(x) : "r"(a) : : P, Q);
  return x + 100;
P:
  return x;
Q:
  return -x;
}

/* one label the asm names with %l and one it does not: only the named one is an
 * edge the asm can take, and the fall-through of a statement that has a stub
 * still reaches its own stores */
__attribute__((noinline)) int n(int a)
{
  int x = a;
  asm goto(MIXED : "=r"(x) : "r"(a) : : P2, Q2);
  goto Q2;
Q2:
  return x + 100;
P2:
  return x;
}

int main(void)
{
  printf("%d\n", f(1));         /* 5   (the bug printed 1) */
  printf("%d\n", g(1));         /* 106 */
  printf("%d\n", h(2));         /* 7   (the bug printed 2) */
  printf("%d\n", k(3));         /* 3   */
  printf("%d\n", k(4));         /* 5   */
  printf("%d\n", m(6));         /* 13  */
  printf("%d\n", m(0));         /* -13 */
  printf("%d\n", n(0));         /* 117 */
  printf("%d\n", n(1));         /* 17  */
  return 0;
}
