#include <stdio.h>

_Alignas(16) char g;
struct S { char c; };
_Alignas(16) struct S gs;
_Alignas(16) char ga[8];
static _Alignas(16) char sl;

/* Prints 1/0 per case so the .expect is target-independent: the object's
 * alignment is 16 everywhere, a derived expression's type (char *) has the
 * pointer alignment, i.e. sizeof(void *), and a char member 1. */
int main(void) {
    gs.c = 0;
    printf("%d %d %d %d %d\n", (int)(__alignof__(g) == 16), (int)(__alignof__(&g) == (int)sizeof(void *)),
           (int)(__alignof__(gs.c) == 1), (int)(__alignof__(ga) == 16), (int)(__alignof__(ga + 0) == (int)sizeof(void *)));
    /* neighbouring shapes the fix must keep or fix: */
    printf("%d %d %d %d\n", (int)(__alignof__(&ga[0]) == (int)sizeof(void *)), (int)(__alignof__(sl) == 16),
           (int)(__alignof__(&sl) == (int)sizeof(void *)), (int)(__alignof__(ga[0]) == 1));
    return gs.c;
}
