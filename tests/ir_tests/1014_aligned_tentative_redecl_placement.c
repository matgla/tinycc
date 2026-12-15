#include <stdio.h>

/* docs/bugs/aligned-attr-tentative-redecl-placement-first-align.md:
 * the largest aligned across all declarations of one name must place the
 * object, not the first declaration's.  gcc prints "0 0 0 0"; the unfixed
 * compiler prints "2 0 2 2". */

/* report reproducer: a tentative re-declaration's larger aligned */
char pad;
__attribute__((aligned(2))) short s;
__attribute__((aligned(8))) short s;

/* neighbouring cases the fix must keep */
char pad2;
__attribute__((aligned(8))) short t;  /* the first declaration being */
__attribute__((aligned(2))) short t;  /* the largest already places right */

/* a definition after a larger tentative must follow the merged aligned too */
char d0 = 1;
__attribute__((aligned(8))) short u;
short u = 5;
char d1 = 2;
__attribute__((aligned(4))) short w;
short w = 7;

int main(void)
{
    printf("%d %d %d %d\n",
           (int)(((unsigned)&s) & 7u),
           (int)(((unsigned)&t) & 7u),
           (int)(((unsigned)&u) & 7u),
           (int)(((unsigned)&w) & 3u));
    return 0;
}