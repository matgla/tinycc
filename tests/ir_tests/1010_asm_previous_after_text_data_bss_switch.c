// docs/bugs/asm-previous-ignores-text-data-bss.md
// .previous must return to the section left by the last section switch, and
// .text/.data/.bss switches must record it like .section/.pushsection do.
// Case 1 is the report's reproducer: GNU as keeps "1 2" in .data.one; the
// unfixed compiler drops ".long 2" into another section (prints "1 0").
// Case 2 is the same pattern with a .text switch in between: it must keep
// working (its ".previous" target is also recorded by the .section directive,
// so an over-broad change must not break it).
#include <stdio.h>
__asm__(".section .data.one,\"aw\"\n"
        ".global tab_d\n"
        "tab_d:\n"
        ".long 1\n"
        ".data\n"
        ".long 100\n"
        ".previous\n"
        ".long 2\n"
        ".text\n");
__asm__(".section .data.two,\"aw\"\n"
        ".global tab_t\n"
        "tab_t:\n"
        ".long 3\n"
        ".text\n"
        ".long 200\n"
        ".previous\n"
        ".long 4\n"
        ".text\n");
extern int tab_d[], tab_t[];
int main(void)
{
  printf("%d %d\n", tab_d[0], tab_d[1]);
  printf("%d %d\n", tab_t[0], tab_t[1]);
  return 0;
}