#include <stdio.h>

/* docs/bugs/asm-popsection-without-pushsection-is-a-hard-error.md —
 * a `.popsection` with no `.pushsection` open: GNU as warns and keeps
 * assembling in the current section, while the compiler errored and
 * rejected the whole unit.  The stray `.popsection` below must not abort
 * the unit: `w` lands in the section `.section` switched to.  The balanced
 * push/pop case after it keeps returning to the pushed section, so the fix
 * must not disturb matching pops. */
__asm__(".data\n"
        ".global v\n.balign 4\nv: .long 7\n"
        ".section .x,\"aw\"\n"
        ".long 8\n"
        ".popsection\n" /* nothing was pushed: warned and ignored */
        ".global w\nw: .long 9\n"
        ".pushsection .y,\"aw\"\n"
        ".global u\nu: .long 11\n"
        ".popsection\n" /* back to .x */
        ".global z\nz: .long 13\n"
        ".text\n");
extern int v, w, u, z;

int main(void)
{
  printf("%d %d %d %d\n", v, w, u, z);
  return 0;
}