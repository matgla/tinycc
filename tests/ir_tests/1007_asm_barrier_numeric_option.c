/* Numeric barrier option: `isb 15`, `dsb 15` and `dmb 15` are valid GNU as
 * (the option given as a number), but armv8m-tcc segfaulted while assembling
 * them: the barrier encoders called get_tok_str(tok, NULL) on the numeric
 * token, which reads the value through the NULL CValue.
 * See docs/bugs/asm-barrier-numeric-option-segfault.md.
 * Case 1 is the report's reproducer, unchanged; cases 2-3 are the same
 * pattern for dsb/dmb (the report's summary names all three); cases 4-5 are
 * the neighbouring correct patterns the fix must keep working (bare barriers
 * and the sy form). */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's reproducer, unchanged */
__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("isb 15" ::: "memory");
  return x + 1;
}

/* case 2: dsb with a numeric option */
__attribute__((noinline)) int dsb_num(int x)
{
  __asm__ volatile("dsb 15" ::: "memory");
  return x + 1;
}

/* case 3: dmb with a numeric option */
__attribute__((noinline)) int dmb_num(int x)
{
  __asm__ volatile("dmb 15" ::: "memory");
  return x + 1;
}

/* case 4: bare barriers still assemble as the full-system option */
__attribute__((noinline)) int bare(int x)
{
  __asm__ volatile("isb\n dsb\n dmb" ::: "memory");
  return x + 1;
}

/* case 5: the sy form is still consumed */
__attribute__((noinline)) int sy(int x)
{
  __asm__ volatile("isb sy\n dsb sy\n dmb sy" ::: "memory");
  return x + 1;
}

#else
__attribute__((noinline)) int f(int x) { return x + 1; }
__attribute__((noinline)) int dsb_num(int x) { return x + 1; }
__attribute__((noinline)) int dmb_num(int x) { return x + 1; }
__attribute__((noinline)) int bare(int x) { return x + 1; }
__attribute__((noinline)) int sy(int x) { return x + 1; }
#endif

int main(void)
{
  printf("%d\n", f(41));
  printf("%d\n", dsb_num(41));
  printf("%d\n", dmb_num(41));
  printf("%d\n", bare(41));
  printf("%d\n", sy(41));
  return 0;
}