#include <stdio.h>

struct Plain { int a; signed char b; };

#pragma pack(push, 1)
__attribute__((noinline)) int f(int x)
{
    _Pragma("GCC diagnostic ignored \"-Wunused-variable\"");
#pragma pack(push, 2)
    struct Q { int a; signed char b; };
    int n = (int)sizeof(struct Q) + x;
    return n;
}
#pragma pack(pop)

struct After { int a; signed char b; };

int main(void)
{
    printf("%d %d %d\n",
           (int)sizeof(struct Plain),
           (int)sizeof(struct After),
           f(0));
    return 0;
}
