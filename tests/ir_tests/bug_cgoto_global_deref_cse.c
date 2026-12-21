/* A value the fall-through path computes before an address-taken label is computed after the label. */
#include <stdio.h>
__attribute__((noinline)) int f(int x, int g)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}
int main(void) { printf("%d %d\n", f(0, 0x1234), f(1, 0x1234)); return 0; }
