/* docs/bugs/asm-goto-after-label-address-taken-undefined-lg-symbol.md:
 * &&L before an `asm goto` that names L left the asm-goto label LG.N
 * undefined ("undefined symbol 'LG.1'"). The same function with &&L after
 * the asm goto links and runs; keep that order working too, plus the
 * address taken through a table (the report's out/ag5.c). */
#include <stdio.h>

#if defined(__TINYC__) || defined(__arm__)
#define ASM_GOTO_L                                                               \
  __asm__ goto("cmp %0, #5\n\tbgt %l[L]" : : "r"(x) : "cc" : L)
#else
#define ASM_GOTO_L                                                               \
  __asm__ goto("cmp $5, %0\n\tjg %l[L]" : : "r"(x) : "cc" : L)
#endif

__attribute__((noinline)) int f_before(int x) {
  void *t = &&L;
  int r = x;
  ASM_GOTO_L;
  r += 10;
  if (x == 0)
    goto *t;
  return r;
L:
  r *= 3;
  return r;
}

__attribute__((noinline)) int f_after(int x) {
  int r = x;
  ASM_GOTO_L;
  r += 10;
  void *t = &&L;
  if (x == 0)
    goto *t;
  return r;
L:
  r *= 3;
  return r;
}

static void *table[1];

__attribute__((noinline)) int f_table(int x) {
  int r = x;
  ASM_GOTO_L;
  r += 10;
  table[0] = &&L;
  if (x == 0)
    goto *table[0];
  return r;
L:
  r *= 3;
  return r;
}

int main(void) {
  printf("%d %d %d\n", f_before(0), f_before(2), f_before(9));
  printf("%d %d %d\n", f_after(0), f_after(2), f_after(9));
  printf("%d %d %d\n", f_table(0), f_table(2), f_table(9));
  return 0;
}