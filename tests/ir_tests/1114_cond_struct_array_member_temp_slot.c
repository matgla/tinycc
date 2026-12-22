#include <stdio.h>
struct S { int arr[4]; long long l; };
__attribute__((noinline)) static struct S mk(int v) { struct S s = {{v, v + 1, v + 2, v + 3}, v * 100LL}; return s; }
__attribute__((noinline)) static int two(const int *a, const int *b) { return a[1] * 1000 + b[2]; }
__attribute__((noinline)) static int run(int c) { struct S a = mk(10), b = mk(20); return two((c ? a : b).arr, (c ? b : a).arr); }
__attribute__((noinline)) static int single(int c) { struct S a = mk(10), b = mk(20); return (c ? a : b).arr[1] * 1000 + (c ? a : b).l; }
__attribute__((noinline)) static int add_elems(int c) { struct S a = mk(10), b = mk(20); return (c ? a : b).arr[1] + (c ? b : a).arr[2]; }
int main(void)
{
    printf("%d\n", run(0));
    printf("%d\n", run(1));
    printf("%d\n", single(0));
    printf("%d\n", single(1));
    printf("%d\n", add_elems(0));
    printf("%d\n", add_elems(1));
    return 0;
}
