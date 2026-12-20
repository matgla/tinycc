#include <stdio.h>
static int gg = 0x1234;
__attribute__((noinline)) int f(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = gg + 1;
skip:
    return a + (gg & 0xff);
}
int main(void) { printf("%d %d\n", f(0), f(1)); return 0; }
