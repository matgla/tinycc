#include <stdint.h>
#include <stdio.h>

struct __attribute__((aligned(256))) Big256 {
    long a, b;
};

struct __attribute__((aligned(512))) Big512 {
    long a, b;
};

__attribute__((noinline))
static long stack_256(long r1, long r2, long r3, long r4, long r5, long r6, long s1,
                      struct Big256 b, long s2)
{
#ifdef __x86_64__
    long ok = ((uintptr_t)&b & 255) == 0 ? 1000 : -9999;
#else
    long ok = ((uintptr_t)&b & 3) == 0 ? 1000 : -9999;
#endif
    return r1 + r2 + r3 + r4 + r5 + r6 + s1 + b.a + b.b + s2 + ok;
}

__attribute__((noinline))
static long stack_512(long r1, long r2, long r3, long r4, long r5, long r6, long s1,
                      struct Big512 b, long s2)
{
#ifdef __x86_64__
    long ok = ((uintptr_t)&b & 511) == 0 ? 1100 : -9999;
#else
    long ok = ((uintptr_t)&b & 3) == 0 ? 1100 : -9999;
#endif
    return r1 + r2 + r3 + r4 + r5 + r6 + s1 + b.a + b.b + s2 + ok;
}

int main(void)
{
    struct Big256 b256 = {33, 44};
    struct Big512 b512 = {33, 44};
    printf("%ld\n", stack_256(1, 2, 3, 4, 5, 6, 7, b256, 8));
    printf("%ld\n", stack_512(1, 2, 3, 4, 5, 6, 7, b512, 8));
    return 0;
}
