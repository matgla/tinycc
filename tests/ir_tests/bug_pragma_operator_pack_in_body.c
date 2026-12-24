/* docs/bugs: tccpp-pragma-pack-push-saved-body-pop-underflow */
// target: next - condition 3 - _Pragma inside a saved body must obey the same deferral as a #pragma pack marker
#include <stdio.h>

struct Pre { int a; signed char b; };

int bump(int x)
{
    _Pragma("pack(push, 1)")
    return x + 2;
}

#pragma pack(pop)

struct Post { int a; signed char b; };

int main(void)
{
    printf("%d %d %d\n", (int)sizeof(struct Pre), (int)sizeof(struct Post), bump(3));
    return 0;
}
