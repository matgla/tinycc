/*
 *  TCC IR - abort_tail_merge must not NOP a noreturn call an `asm goto` jumps to
 *
 *  The report's reproducer (docs/bugs/abort-tail-merge-ignores-asm-goto-entry.md):
 *  the merged guard site is `JUMPIF; call noreturn`.  The `asm goto` label lands
 *  on the second site's entry; the pass NOPs it and retargets only JUMP/JUMPIF
 *  predecessors, so the asm edge falls through the NOPs and die() never runs.
 *  The controls keep the merge firing where it is correct: two guards without
 *  asm goto (g), and an asm goto onto the kept-inline sink itself (h).  Their
 *  trap() longjmps back so the reproducer's die()/exit(0) still runs last.
 */

#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
static jmp_buf jb;
static __attribute__((noinline, noreturn)) void die(void) { puts("die"); exit(0); }
static __attribute__((noinline, noreturn)) void trap(void) { puts("trap"); longjmp(jb, 1); }
__attribute__((noinline)) int f(int a, int b, int c)
{
  if (a == 100)
    die();
#ifdef __TINYC__
  __asm__ goto("cmp %0, #0\n\tbne %l1" : : "r"(c) : "cc" : bad);
#else
  if (c)
    goto bad;
#endif
  if (b > 5)
  {
  bad:
    die();
  }
  return a + b;
}

/* control: the same merged guards, no asm goto; the merge must keep working */
__attribute__((noinline)) int g(int a, int b)
{
  if (a == 100)
    trap();
  if (b > 5)
    trap();
  return a + b;
}

/* control: the asm goto targets the site the pass keeps inline (the sink) */
__attribute__((noinline)) int h(int a, int b, int c)
{
  if (a == 100)
  {
  sink:
    trap();
  }
#ifdef __TINYC__
  __asm__ goto("cmp %0, #0\n\tbne %l1" : : "r"(c) : "cc" : sink);
#else
  if (c)
    goto sink;
#endif
  if (b > 5)
    trap();
  return a + b;
}

int main(void)
{
  if (setjmp(jb) == 0)
    g(1, 100);
  printf("%d\n", g(1, 2));
  if (setjmp(jb) == 0)
    h(1, 2, 1);
  printf("%d\n", h(1, 2, 0));
  printf("%d\n", f(1, 2, 0));
  printf("%d\n", f(1, 2, 1));
  return 0;
}