#include <stdio.h>

/* docs/bugs/asm-if-condition-truncated-to-int.md: `.if EXPR` tested
 * asm_int_expr(s1) != 0, but asm_int_expr returns int while ExprValue.v is
 * uint64_t, so any value whose low 32 bits are zero (e.g. 0x100000000)
 * counted as false. GAS tests the whole 64-bit value. */

/* the report's reproducer, unchanged */
__asm__(".data\n.global g1\n.balign 4\ng1:\n.if 0x100000000\n.long 1\n.else\n.long 2\n.endif\n.text\n");
extern int g1;

/* neighbouring cases the fix must keep */
__asm__(".data\n"
        ".global g2\n.balign 4\ng2:\n.if 0\n.long 1\n.else\n.long 2\n.endif\n"          /* false stays false */
        ".global g3\n.balign 4\ng3:\n.if 1\n.long 1\n.else\n.long 2\n.endif\n"          /* true stays true */
        ".global g4\n.balign 4\ng4:\n.if 0x200000000\n.long 1\n.else\n.long 2\n.endif\n" /* another truncated-to-zero value */
        ".global g5\n.balign 4\ng5:\n.if -1\n.long 1\n.else\n.long 2\n.endif\n"         /* negative stays true */
        ".text\n");
extern int g2, g3, g4, g5;

int main(void)
{
  printf("%d\n", g1);
  printf("%d %d %d %d\n", g2, g3, g4, g5);
  return 0;
}