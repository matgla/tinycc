// docs/bugs/asm-previous-ignores-text-data-bss.md — the popsection half,
// found in review of the first fix: after .pushsection/.popsection,
// .previous must return to the section saved at the push (the section the
// asm started in), not to the section the pop left.  Case 1 is the report's
// popsection example, case 2 the reviewer's variant with no preceding
// .section.  caught/caught2 label that starting section (.text); GNU as puts
// the stray .long (3, 30) there, and so must .popsection + .previous.  On the
// base compiler case 1's 3 lands in .a and caught reads something else; with
// the first fix both strays land in the pushed section (.b/.b2) instead,
// regressing case 2 as well.  The test only passes when .popsection restores
// the section saved at the push together with the .previous target.
#include <stdio.h>
__asm__(".global caught\n"
        "caught:\n"
        ".section .a,\"aw\"\n"
        ".global tab_a\n"
        "tab_a:\n"
        ".long 1\n"
        ".pushsection .b,\"aw\"\n"
        ".global tab_b\n"
        "tab_b:\n"
        ".long 2\n"
        ".popsection\n"
        ".previous\n"
        ".long 3\n"
        ".text\n");
__asm__(".global caught2\n"
        "caught2:\n"
        ".pushsection .b2,\"aw\"\n"
        ".global tab_b2\n"
        "tab_b2:\n"
        ".long 20\n"
        ".popsection\n"
        ".previous\n"
        ".long 30\n"
        ".text\n");
extern int tab_a[], tab_b[], caught[], tab_b2[], caught2[];
int main(void)
{
  printf("%d %d %d\n", tab_a[0], tab_b[0], caught[0]);
  printf("%d %d\n", tab_b2[0], caught2[0]);
  return 0;
}