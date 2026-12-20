#include <stdio.h>
#include <stddef.h>

struct Sqi {
    int x __attribute__((mode(QI)));
};

struct Smix {
    int a __attribute__((mode(QI)));
    int b __attribute__((mode(HI)));
    int c;
    int d __attribute__((mode(DI)));
};

struct Spre {
    __attribute__((mode(QI))) int pre;
    int y;
};

__attribute__((noinline)) int f_qi(int x __attribute__((mode(QI)))) { return (int)sizeof x * 1000 + x; }
__attribute__((noinline)) int f_hi(int x __attribute__((mode(HI)))) { return (int)sizeof x * 1000 + x; }
__attribute__((noinline)) int f_di(int x __attribute__((mode(DI)))) { return (int)sizeof x * 1000 + x; }
__attribute__((noinline)) int f_si(int x __attribute__((mode(SI)))) { return (int)sizeof x * 1000 + x; }
__attribute__((noinline)) int f_pre(__attribute__((mode(QI))) int x) { return (int)sizeof x * 1000 + x; }

int main(void)
{
    struct Sqi sqi = { 7 };
    struct Smix smix = { 1, 2, 3, 4 };
    struct Spre spre = { 5, 6 };
    printf("%d %d %d\n", (int)sizeof(struct Sqi), sqi.x, (int)sizeof(struct Sqi));
    printf("%d %d %d %d %d %d\n", (int)sizeof(struct Smix), (int)offsetof(struct Smix, b),
           (int)offsetof(struct Smix, c), (int)offsetof(struct Smix, d), smix.b, smix.d);
    printf("%d %d\n", (int)sizeof(struct Spre), (int)offsetof(struct Spre, y));
    printf("%d %d %d %d %d\n", f_qi(5), f_hi(5), f_di(5), f_si(5), f_pre(5));
    {
        int loc __attribute__((mode(QI)));
        printf("%d\n", (int)sizeof loc);
    }
    return 0;
}
