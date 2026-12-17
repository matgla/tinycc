#include <stdio.h>

/* docs/bugs/asm-if-logical-and-or-rejected.md reproducer, unchanged */
__asm__(".data\n.globl ia\nia:\n"
        ".if (1 == 1) && (2 == 2)\n.long 1\n.else\n.long 2\n.endif\n.text\n");
extern int ia;

/* || with a nonzero right operand, result 1/0 */
__asm__(".data\n.globl ib\nib:\n"
        ".if 0 || 5\n.long 7\n.else\n.long 8\n.endif\n.text\n");
extern int ib;

/* && binds looser than == (no parentheses needed) */
__asm__(".data\n.globl ic\nic:\n"
        ".if 1 == 1 && 2 == 2\n.long 3\n.else\n.long 4\n.endif\n.text\n");
extern int ic;

/* && / || fold to 0/1 in constant expressions */
__asm__(".data\n.globl id\nid:\n.long 3 && 0\n"
        ".globl id2\nid2:\n.long 2 || 0\n"
        ".globl id3\nid3:\n.long 4 && 7\n");
extern int id, id2, id3;

/* && and || chain at the same level (left associative) */
__asm__(".data\n.globl ie\nie:\n"
        ".if 1 && 0 || 1 && 1\n.long 5\n.else\n.long 6\n.endif\n.text\n");
extern int ie;

int main(void)
{
    printf("%d %d %d %d %d %d %d\n", ia, ib, ic, id, id2, id3, ie);
    return 0;
}
