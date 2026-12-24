/* asm("text" : ) with an empty output list closed at once by ')' must be
 * accepted (docs/bugs/asm-empty-output-list-string-constant-expected.md).
 * The neighbouring shapes that already work (empty list before a second ':'
 * and an empty input list before ')') stay here so a too-broad fix shows. */
#include <stdio.h>

__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("nop" : );   /* the report's reproducer */
  return x;
}

__attribute__((noinline)) int g(int x)
{
  int y;
  __asm__("nop" : : "r"(x));    /* empty output list before the second ':' */
  __asm__("" : "=r"(y) : );     /* empty input list before ')' */
  __asm__("nop" : : );          /* both lists empty */
  (void)y;                      /* the empty-template asm leaves y undefined */
  return x;
}

int main(void)
{
  printf("%d %d\n", f(5), g(6));
  return 0;
}