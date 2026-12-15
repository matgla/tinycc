/* alignof-of-aligned-member-ignored.md: __alignof__ of a member declared
   _Alignas(N) / aligned(N) must give the member's declared alignment, not
   the member type's alignment (1).  Local and global bases, both spellings,
   and a member of an over-aligned global (the object's own alignment must
   not leak into the member).  Neighbouring cases the fix must keep: the
   object itself, a plain member, and &member (a pointer -- printed as a
   comparison with the pointer's own alignment so the expected output does
   not depend on the pointer size). */
#include <stdio.h>

struct D { _Alignas(8) char m; char n; };
struct D2 { char m __attribute__((aligned(8))); char n; };
struct P { char a; int b; };
struct E { _Alignas(8) char m; char n; };

_Alignas(16) struct E ge;
struct E q;

int main(void)
{
    struct D d; d.m = 0; d.n = 0;

    /* the report's reproducer, unchanged */
    printf("%d %d\n", (int)__alignof__(d), (int)__alignof__(d.m));

    /* the aligned(N) attribute spelling; the plain member keeps its
       type's alignment */
    struct D2 d2; d2.m = 0; d2.n = 0;
    printf("%d %d\n", (int)__alignof__(d2.m), (int)__alignof__(d2.n));

    /* a plain member of a plain struct keeps its type's alignment; the
       object itself keeps its declared alignment; &member is the pointer's
       alignment, not the member's */
    struct P p; p.a = 0; p.b = 0;
    printf("%d %d %d\n", (int)__alignof__(p.b), (int)__alignof__(d),
           (int)(__alignof__(&d.m) == __alignof__(char *)));

    /* a global member: its declared alignment, not the type's, and not an
       over-aligned object's own alignment */
    ge.m = 0; ge.n = 0; q.m = 0; q.n = 0;
    printf("%d %d %d %d\n", (int)__alignof__(q), (int)__alignof__(q.m),
           (int)__alignof__(ge), (int)__alignof__(ge.m));
    return d.m + d2.m + p.b;
}