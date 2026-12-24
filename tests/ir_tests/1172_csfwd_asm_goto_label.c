/* copy_source_load_fwd: a label that only an `asm goto` reaches must count
 * as an entry into the copy->read region.  The asm goto below jumps over
 * `x = G`, so forwarding the later `x.i` read to `G.i` (as if the copy had
 * run) makes f(1) wrongly return 0.  docs/bugs/csfwd-ignores-asm-goto-label.md */
#include <stdio.h>
struct S { int i; int j; };
struct S G = {5, 6};

__attribute__((noinline)) int f(int c) {
  struct S x;
  int t;
  x.i = 0;
#if defined(__TINYC__)
  if (c) __asm__ goto("b %l[lab]" : : : : lab);
#else
  if (c) __asm__ goto("jmp %l[lab]" : : : : lab);
#endif
  x = G;
lab:
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}

/* neighbour: a plain asm statement (no goto labels) before the copy cannot
 * skip it, so the same copy->read shape stays correct. */
__attribute__((noinline)) int plain_asm(int c) {
  struct S x;
  int t;
  x.i = 0;
  if (c)
#if defined(__TINYC__)
    __asm__ volatile("nop" ::: "memory");
#else
    __asm__ volatile("nop" ::: "memory");
#endif
  x = G;
  t = G.i;
  if (x.i != t) return 1;
  return 0;
}

/* neighbour: an asm goto after the copy and the read, to a label past the
 * check, does not skip the copy either. */
__attribute__((noinline)) int after_read(int c) {
  struct S x;
  int t;
  x = G;
  t = G.i;
#if defined(__TINYC__)
  if (c) __asm__ goto("b %l[lab]" : : : : lab);
#else
  if (c) __asm__ goto("jmp %l[lab]" : : : : lab);
#endif
  if (x.i != t) return 1;
lab:
  return 0;
}

int main(void) {
  printf("%d %d %d %d %d %d\n", f(0), f(1), plain_asm(0), plain_asm(1),
         after_read(0), after_read(1));
  return 0;
}
