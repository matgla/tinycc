/* docs/bugs: unary-union-cast-temp-slot-reuse-overwrites-live-result */
// target: unary_union_cast - condition 1 - two union-cast results live at once must not share one temp slot
#include <stdio.h>

union B { int i; unsigned char c[4]; };

__attribute__((noinline))
int two_live(int a, int b)
{
    return ((union B)a).i + ((union B)b).i;
}

__attribute__((noinline))
int nested(int a)
{
    return ((union B)((union B)a)).i + ((union B)(a + 1)).i * 2;
}

__attribute__((noinline))
int mixed(int a)
{
    union B x;
    x = (union B)a;             /* runtime temp path, then a real store */
    return x.i + ((union B)(a * 2)).c[0];
}

int main(void)
{
    printf("%d %d %d\n", two_live(3, 4), nested(5), mixed(6));
    return 0;
}
