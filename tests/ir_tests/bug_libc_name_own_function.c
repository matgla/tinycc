/*
 *  TCC Tests - A function of this unit named like a C library function is its own body
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* memcpy, memmove, strlen, memcmp and exit are reserved only with their header
 * (C11 7.1.3), so a static function may take the name.  The optimizer, the
 * frame passes and the x86_64 backend knew these functions by name: frame_dfe
 * lowered a user memcpy into word copies, frame_callee_nocapture took a user
 * strlen/memcmp for one that keeps no pointer, x86_64 inlined memcpy as movdqu,
 * and tcc_ir_callee_is_noreturn deleted the code after a static exit defined
 * later (its definition not seen yet, -O0), and the frontend inlined a static
 * abs as the builtin.  Fix: ir_opt_helper_table_name /
 * ir_opt_sym_is_library_helper on every lookup by name. */
#include <stdio.h>

#define NI __attribute__((noinline))

static void exit(int code);

/* not a copy, and it keeps the destination */
static int *keep;
static NI void *memcpy(void *d, const void *s, unsigned long n)
{
    int *dp = (int *)d;
    const int *sp = (const int *)s;
    for (unsigned long i = 0; i < n / sizeof(int); i++)
        dp[i] = sp[i] + 1;
    keep = dp;
    return d;
}

static NI int abs(int x)
{
    return x + 1000;
}

static NI void *memmove(void *d, const void *s, unsigned long n)
{
    int *dp = (int *)d;
    const int *sp = (const int *)s;
    for (unsigned long i = 0; i < n / sizeof(int); i++)
        dp[i] = sp[i] * 3;
    return d;
}

static const char *keep_s;
static NI unsigned long strlen(const char *s)
{
    unsigned long n = 0;
    while (s[n])
        n++;
    keep_s = s;
    return n;
}

static const void *k0, *k1;
static NI int memcmp(const void *a, const void *b, unsigned long n)
{
    const unsigned char *x = a, *y = b;
    int r = 0;
    for (unsigned long i = 0; i < n; i++)
        if (x[i] != y[i])
            r = x[i] < y[i] ? -1 : 1;
    k0 = a;
    k1 = b;
    return r;
}

NI int f_memcpy(int a)
{
    int s[16], d[16], other[16];
    for (int i = 0; i < 16; i++)
        s[i] = a + i;
    memcpy(d, s, sizeof s);
    for (int i = 0; i < 16; i++)
        other[i] = 1000 + i;
    return d[0] * 100 + d[15] + keep[1] * 10000 + other[0] * 1000000;
}

NI int f_memmove(int a)
{
    int s[8], d[16];
    for (int i = 0; i < 8; i++)
        s[i] = a + i;
    for (int i = 0; i < 16; i++)
        d[i] = 7;
    memmove(d, s, 8 * sizeof(int));
    return d[0] * 100 + d[7] * 10 + d[8];
}

NI int f_strlen(int a)
{
    char buf[8], other[8];
    for (int i = 0; i < 7; i++)
        buf[i] = (char)('a' + ((a + i) % 20));
    buf[7] = 0;
    unsigned long n = strlen(buf);
    for (int i = 0; i < 8; i++)
        other[i] = (char)('A' + i);
    return (int)n * 100 + keep_s[0] + other[0];
}

NI int f_memcmp(int a)
{
    int s[4], d[4];
    for (int i = 0; i < 4; i++)
        s[i] = a + i;
    int r = memcmp(s, s, sizeof s);
    for (int i = 0; i < 4; i++)
        d[i] = 900 + i;
    return r * 1000 + ((const int *)k0)[0] + ((const int *)k1)[3] + d[0];
}

NI int f_exit(int x)
{
    int r = 7;
    if (x > 0)
    {
        exit(1);
        r = 42;
    }
    return r;
}

static NI void exit(int code)
{
    printf("exit called %d\n", code);
}

int main(void)
{
    printf("%d\n", f_memcpy(10));
    printf("%d\n", f_memmove(3));
    printf("%d\n", f_strlen(1));
    printf("%d\n", f_memcmp(2));
    printf("%d\n", abs(-3));
    printf("%d\n", f_exit(1));
    printf("%d\n", f_exit(0));
    return 0;
}
