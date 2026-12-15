/* alignof-of-aligned-array-member-ignored.md: __alignof__ of an array member
   declared _Alignas(N) / aligned(N) must give the member's declared alignment,
   not the element type's alignment (1).  An array member is never an lvalue,
   so the VT_LVAL gate at the __alignof__ site must not hide the mark there.
   Neighbouring cases the fix must keep: the plain array member keeps the
   element type's alignment, a decayed array keeps the pointer's alignment,
   and an over-aligned object's own alignment does not leak into its member. */
#include <stdio.h>

struct A { _Alignas(8) char arr[4]; char n; };
struct A2 { char arr[4] __attribute__((aligned(8))); char n; };
struct B { char arr[4]; char n; };

_Alignas(16) struct B g;
struct B gq;

int main(void)
{
    /* the report's reproducer, unchanged */
    struct A a; a.n = 0;
    printf("%d %d %d\n", (int)__alignof__(a.arr), (int)__alignof__(a.n), (int)__alignof__(a));

    /* the aligned(N) attribute spelling; the plain member keeps its
       element type's alignment */
    struct A2 a2; a2.n = 0;
    printf("%d %d\n", (int)__alignof__(a2.arr), (int)__alignof__(a2.n));

    struct B b; b.n = 0;
    printf("%d %d\n", (int)__alignof__(b.arr), (int)__alignof__(b.n));

    /* a decayed array (a.arr + 0 is a char *) keeps the pointer's
       alignment, as gcc does */
    printf("%d\n", (int)(__alignof__(a.arr + 0) == __alignof__(char *)));

    /* global bases: the member's declared alignment, and the over-aligned
       object's own alignment (16) must not leak into the plain member */
    gq.n = 0; g.n = 0;
    printf("%d %d %d %d\n", (int)__alignof__(gq.arr), (int)__alignof__(g.arr),
           (int)__alignof__(g), (int)__alignof__(gq));
    return a.n;
}