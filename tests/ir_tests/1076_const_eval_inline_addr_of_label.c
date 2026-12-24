#include <stdio.h>

static int jt(int x) { void *p = x ? &&a : &&b; goto *p; a: return 1; b: return 2; }
static inline int jti(int x) { void *p = x ? &&a : &&b; goto *p; a: return 1; b: return 2; }
static inline int land(int x) { return x && 3; }
static inline int plus_one(int x) { return x + 1; }

__attribute__((noinline)) static int g0(void) { return jt(0); }
__attribute__((noinline)) static int g1(void) { return jt(1); }
__attribute__((noinline)) static int gi0(void) { return jti(0); }
__attribute__((noinline)) static int gi1(void) { return jti(1); }
__attribute__((noinline)) static int gl1(void) { return land(1); }
__attribute__((noinline)) static int gl0(void) { return land(0); }
__attribute__((noinline)) static int gp(void) { return plus_one(41); }

int main(void)
{
    volatile int v = 0;
    printf("%d %d %d %d %d %d %d %d %d\n", g0(), g1(), gi0(), gi1(),
           gl1(), gl0(), gp(), jt(v), jti(v));
    return 0;
}
