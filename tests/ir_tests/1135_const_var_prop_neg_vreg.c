#include <stdio.h>

union X { int i; unsigned short h[2]; };
union V { int i; unsigned char c[4]; };

__attribute__((noinline)) int sum16(const unsigned short *p) { return p[0] + p[1]; }
__attribute__((noinline)) int sum8(const unsigned char *p) { return p[0] + p[1] * 10 + p[2] * 100 + p[3] * 1000; }
__attribute__((noinline)) int g16(int a) { return sum16(((union X)0x00020003).h) + a; }
__attribute__((noinline)) int g8(int a) { return sum8(((union V)0x04030201).c) + a; }
__attribute__((noinline)) int gval(int a) { return ((union X)0x00020003).i + a; }

int main(void)
{
    printf("%d %d %d\n", g16(1), g8(1), gval(1));
    return 0;
}
