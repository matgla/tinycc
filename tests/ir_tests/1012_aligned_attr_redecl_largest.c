/* docs/bugs/aligned-attr-redecl-first-wins-not-largest.md:
 * a re-declaration's larger aligned() must win over the first one's smaller
 * alignment (GCC keeps the maximum); a smaller re-declaration must not
 * lower it either. */
#include <stdio.h>

__attribute__((aligned(4))) char q;
__attribute__((aligned(32))) char q;

__attribute__((aligned(16))) int r;
__attribute__((aligned(4))) int r;

__attribute__((aligned(2))) short s;
__attribute__((aligned(8))) short s;

int main(void)
{
    printf("%d %d %d\n", (int)__alignof__(q), (int)__alignof__(r), (int)__alignof__(s));
    return 0;
}