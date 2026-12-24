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
__attribute__((noinline)) int plain(int x)
{
    int a = 0;
    if (x)
        goto skip;
    a = gg + 1;
skip:
    return a + (gg & 0xff);
}
__attribute__((noinline)) int tofirst(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[0];
first:
    a = gg + 1;
skip:
    return a + (gg & 0xff);
}
__attribute__((noinline)) int init2(int x)
{
    int a = gg + 2;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = gg + 1;
skip:
    return a + (gg & 0xff);
}
__attribute__((noinline)) int viavtemp(int x)
{
    int a = 0, t = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    t = gg + 1;
    a = t;
skip:
    return a + (gg & 0xff);
}
__attribute__((noinline)) int subcase(int x)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = gg - 1;
skip:
    return a + (gg & 0xff);
}
int main(void)
{
    printf("%d %d\n", f(0), f(1));
    printf("%d %d\n", plain(0), plain(1));
    printf("%d %d\n", tofirst(0), tofirst(1));
    printf("%d %d\n", init2(0), init2(1));
    printf("%d %d\n", viavtemp(0), viavtemp(1));
    printf("%d %d\n", subcase(0), subcase(1));
    return 0;
}
