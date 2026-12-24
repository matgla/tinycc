#include <stdio.h>
#include <stddef.h>

typedef int AI[3] __attribute__((aligned(16)));
typedef int I16 __attribute__((aligned(16)));
__attribute__((aligned(16))) typedef int AIlead[3];
__attribute__((aligned(16))) typedef int I16lead;
typedef int I8 __attribute__((aligned(8)));
typedef int Plain;

struct Q { char c; AI a; };

int main(void)
{
    printf("%d %d\n", (int)sizeof(struct Q), (int)offsetof(struct Q, a));
    printf("%d %d\n", (int)sizeof(AI), (int)_Alignof(AI));
    printf("%d %d\n", (int)sizeof(I16), (int)_Alignof(I16));
    printf("%d %d\n", (int)sizeof(AIlead), (int)_Alignof(AIlead));
    printf("%d %d\n", (int)sizeof(I16lead), (int)_Alignof(I16lead));
    printf("%d %d\n", (int)sizeof(I8), (int)_Alignof(I8));
    printf("%d %d\n", (int)sizeof(Plain), (int)_Alignof(Plain));
    printf("%d %d\n", (int)sizeof(int), (int)_Alignof(int));
    printf("%d %d\n", (int)__alignof__(AI), (int)__alignof__(I16));
    printf("%d\n", (int)(_Alignof(AI *) == _Alignof(int *) && _Alignof(I16 *) == _Alignof(int *)));
    printf("%d\n", (int)_Alignof(int __attribute__((aligned(16)))));
    printf("%d\n", (int)_Alignof(__attribute__((aligned(16))) int));
    return 0;
}
