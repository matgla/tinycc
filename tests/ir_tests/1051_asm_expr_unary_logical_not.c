#include <stdio.h>

/* docs/bugs/asm-expr-unary-logical-not-rejected.md: asm_expr_unary handled
 * '-' and '~' but not unary '!', so GAS's `.if !0` was rejected with
 * "bad expression syntax [!]".  GAS evaluates !expr as logical NOT:
 * !0 == 1, !5 == 0. */

/* the report's reproducer, unchanged */
__asm__(".data\n"
        ".global not_vals\n"
        "not_vals:\n"
        ".if !0\n"
        "  .long 1\n"
        ".else\n"
        "  .long 0\n"
        ".endif\n"
        ".if !5\n"
        "  .long 1\n"
        ".else\n"
        "  .long 0\n"
        ".endif\n"
        ".text\n");
extern int not_vals[2];

/* neighbouring cases the fix must keep */
__asm__(".data\n"
        ".global keep\n"
        ".balign 4\n"
        "keep:\n"
        ".if !1\n"
        "  .long 1\n"
        ".else\n"
        "  .long 0\n"
        ".endif\n"
        ".if ~0\n"
        "  .long 1\n"
        ".else\n"
        "  .long 0\n"
        ".endif\n"
        ".if -1\n"
        "  .long 1\n"
        ".else\n"
        "  .long 0\n"
        ".endif\n"
        ".text\n");
extern int keep[3];

int main(void)
{
  printf("%d %d\n", not_vals[0], not_vals[1]);
  printf("%d %d %d\n", keep[0], keep[1], keep[2]);
  return 0;
}