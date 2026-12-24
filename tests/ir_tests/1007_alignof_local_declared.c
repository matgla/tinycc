/* alignof-of-local-ignores-declared-alignment.md: __alignof__ of a local
   declared _Alignas(N) / aligned(N) must give N, as it does for a global.
   Objects without a declared alignment, and expressions that are not the
   object itself (a + 0, &a), keep their type's alignment.  The &a case is
   printed as a comparison with the pointer's own alignment so the expected
   output does not depend on the pointer size. */
#include <stdio.h>

_Alignas(16) char g;
_Alignas(8) int gi;
char gn;

struct S1 { char c; };
struct S2 { char c; };

int main(void)
{
    _Alignas(16) char a = 0;
    _Alignas(8) int i = 0;
    char n = 0;
    char __attribute__((aligned(32))) av = 0;
    struct S1 s;
    s.c = 0;
    _Alignas(8) struct S2 sa;
    sa.c = 0;

    /* the report's reproducer, unchanged */
    printf("%d %d\n", (int)__alignof__(g), (int)__alignof__(a));
    /* the same for other declared objects and types */
    printf("%d %d\n", (int)__alignof__(gi), (int)__alignof__(i));
    printf("%d %d\n", (int)__alignof__(av), (int)__alignof__(sa));
    /* undeclared objects keep their type's alignment */
    printf("%d %d\n", (int)__alignof__(gn), (int)__alignof__(n));
    printf("%d %d\n", (int)__alignof__(s), (int)__alignof__(1));
    /* expressions that are not the object itself keep the type's alignment:
       a + 0 is the promoted type, &a stays the pointer's alignment */
    printf("%d %d\n", (int)__alignof__(a + 0), (int)(__alignof__(&a) == __alignof__(char *)));
    return a;
}