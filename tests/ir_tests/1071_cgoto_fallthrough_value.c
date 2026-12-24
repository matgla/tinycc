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
__attribute__((noinline)) int gfun(int x, int g)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[0];
first:
    a = g + 1;
skip:
    return a + (g & 0xff);
}
__attribute__((noinline)) int h(int x, int g)
{
    int a = g + 2;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    return a;
}
__attribute__((noinline)) int subcase(int x, int g)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g - 1;
skip:
    return a + (g & 0xff);
}
__attribute__((noinline)) int atlabel(int x, int g)
{
    int a = 0, b = 0;
    void *targets[2] = { &&mid, &&end };
    if (x)
        goto *targets[1];
mid:
    a = g + 1;
    b = g & 0xff;
    return a + b;
end:
    return 7;
}
__attribute__((noinline)) int plain(int x, int g)
{
    int a = 0;
    if (x)
        goto skip;
    a = g + 1;
skip:
    return a + (g & 0xff);
}
int main(void)
{
    printf("%d %d\n", f(0, 0x1234), f(1, 0x1234));
    printf("%d %d\n", gfun(0, 0x1234), gfun(1, 0x1234));
    printf("%d %d\n", h(0, 0x1234), h(1, 0x1234));
    printf("%d %d\n", subcase(0, 0x1234), subcase(1, 0x1234));
    printf("%d %d\n", atlabel(0, 0x1234), atlabel(1, 0x1234));
    printf("%d %d\n", plain(0, 0x1234), plain(1, 0x1234));
    return 0;
}
