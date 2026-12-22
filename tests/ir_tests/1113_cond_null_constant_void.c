#include <stdio.h>

__attribute__((noinline)) static int run_void_first_int(int c)
{
    return _Generic((c ? 0 : (void *)0), void *: 1, int: 2, default: 3);
}

__attribute__((noinline)) static int run_void_swapped(int c)
{
    return _Generic((c ? (void *)0 : 0), void *: 1, int: 2, default: 3);
}

__attribute__((noinline)) static int run_int_ptr_int_first(int c)
{
    return _Generic((c ? 0 : (int *)0), int *: 11, void *: 1, int: 2, default: 3);
}

__attribute__((noinline)) static int run_int_ptr_swapped(int c)
{
    return _Generic((c ? (int *)0 : 0), int *: 11, void *: 1, int: 2, default: 3);
}

__attribute__((noinline)) static int run_both_void_ptr(int c)
{
    return _Generic((c ? (void *)0 : (void *)0), void *: 1, int: 2, default: 3);
}

__attribute__((noinline)) static int run_both_int(int c)
{
    return _Generic((c ? 0 : 0), int: 2, default: 3);
}

__attribute__((noinline)) static int run_char_ptr_int_first(int c)
{
    return _Generic((c ? 0 : (char *)0), char *: 4, int: 2, default: 3);
}

__attribute__((noinline)) static int run_value(int c)
{
    void *p = (c ? 0 : (void *)0);
    int *q = (c ? 0 : (int *)0);
    return (p == (void *)0) + 2 * (q == (int *)0);
}

int main(void)
{
    volatile int one = 1;
    volatile int zero = 0;
    printf("%d\n", run_void_first_int(one));
    printf("%d\n", run_void_first_int(zero));
    printf("%d\n", run_void_swapped(one));
    printf("%d\n", run_void_swapped(zero));
    printf("%d\n", run_int_ptr_int_first(one));
    printf("%d\n", run_int_ptr_int_first(zero));
    printf("%d\n", run_int_ptr_swapped(one));
    printf("%d\n", run_int_ptr_swapped(zero));
    printf("%d\n", run_both_void_ptr(one));
    printf("%d\n", run_both_int(one));
    printf("%d\n", run_char_ptr_int_first(one));
    printf("%d\n", run_value(one));
    printf("%d\n", run_value(zero));
    return 0;
}
