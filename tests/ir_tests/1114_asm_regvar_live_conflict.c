// expect: 170 40
#include <stdio.h>

__attribute__((noinline))
static int test_regvar_live(int a, int b, int c, int d) {
    int l0 = a + 1;
    int l1 = b + 2;
    int l2 = c + 3;
    int l3 = d + 4;
    register int r0v __asm__("r0") = a * 2;
    register int r1v __asm__("r1") = b * 2;
    int res;
    __asm__("add %0, %1, %2" : "=r"(res) : "r"(r0v), "r"(r1v));
    return res + l0 + l1 + l2 + l3;
}

__attribute__((noinline))
static int test_regvar_r4(int a, int b, int c, int d, int e, int f) {
    int v1 = a + b;
    int v2 = c + d;
    int v3 = e + f;
    int v4 = a * 2;
    int v5 = b * 2;
    register int rv __asm__("r4") = 7;
    int res;
    __asm__("add %0, %1, #1" : "=r"(res) : "r"(rv));
    return res + v1 + v2 + v3 + v4 + v5 - (v1 + v2 + v3 + v4 + v5) + 32;
}

int main(void) {
    printf("%d %d\n", test_regvar_live(10, 20, 30, 40), test_regvar_r4(1, 2, 3, 4, 5, 6));
    return 0;
}
