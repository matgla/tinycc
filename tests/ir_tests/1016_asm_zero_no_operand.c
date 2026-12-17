/* .zero with no operand: GNU as treats it as a no-op (0 bytes emitted).
   Reproducer from docs/bugs/asm-zero-no-operand-rejected.md, plus
   neighbouring cases the fix must keep working. */
#include <stdio.h>

__asm__(".data\n"
        ".global tab\n"
        "tab:\n"
        ".byte 1\n"
        ".zero\n"
        ".byte 2\n"
        ".text\n");

__asm__(".data\n"
        ".global tab2\n"
        "tab2:\n"
        ".byte 3\n"
        ".zero 2\n"
        ".byte 4\n"
        ".zero\n"
        ".byte 5\n"
        ".text\n");

extern unsigned char tab[];
extern unsigned char tab2[];

int main(void)
{
  printf("%d %d\n", tab[0], tab[1]);
  printf("%d %d %d\n", tab2[0], tab2[1], tab2[2]);
  return 0;
}