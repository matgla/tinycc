/* alignof-of-array-local-ignores-declared-alignment.md: __alignof__ of a
   local array declared _Alignas(N) must give N, as the same declaration at
   file scope does.  The local array's value is VT_LOCAL without VT_LVAL, so
   the local-object branch of the __alignof__ site missed it and fell back to
   the element's alignment.  Cases the fix must keep: the array's sizeof is
   still the array's size, &la stays the pointer's alignment, and element
   accesses keep the element's type's alignment.  &la / &p are printed as
   comparisons with the pointer's own alignment so the expected output does
   not depend on the pointer size. */
#include <stdio.h>

/* the report's reproducer, unchanged */
_Alignas(16) char ga[4];

int main(void)
{
    _Alignas(16) char la[4];
    _Alignas(8) int li[2];
    char ln[4];
    char *lp;

    la[0] = 0;
    printf("%d %d\n", (int)__alignof__(ga), (int)__alignof__(la));

    /* the same for an aligned local array of another element type */
    printf("%d\n", (int)__alignof__(li));
    /* an undeclared local array keeps the element's alignment */
    printf("%d\n", (int)__alignof__(ln));
    /* the array's sizeof is still the array's size, not a pointer's */
    printf("%d %d\n", (int)sizeof(la), (int)sizeof(li));
    /* addresses of the array and of a pointer variable stay out: they are
       pointer-typed, so they keep the pointer's alignment */
    lp = la;
    printf("%d %d\n",
           (int)(__alignof__(&la) == __alignof__(char *)),
           (int)(__alignof__(lp) == __alignof__(char *)));
    /* an element access keeps the element type's alignment */
    printf("%d\n", (int)__alignof__(la[0]));
    return la[0];
}