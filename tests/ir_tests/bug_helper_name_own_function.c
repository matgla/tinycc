/*
 *  TCC Tests - A function this unit defines is not the library helper it is named like
 *
 *  Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The optimizer knows what library helpers do from their NAMES: the table of
 * pure functions (func_purity.c), the aeabi and "const" helper lists
 * (purity.c).  A name in them is legal C for a function this unit defines
 * (`static int log(int)` when <math.h> is not included), and that body is what
 * runs.  tcc_ir_get_func_purity answered from the table before looking at the
 * body (global_sl_fwd forwarded a store over the call, pure_call_cse merged two
 * calls), dse deleted a void call by name, ssa:dce an unused result's call.
 * Fix: one test, ir_opt_helper_table_name, gives every pass the name only
 * when the symbol can be the library's.  And `modf` writes through its second
 * argument: it was in the table as CONST, it is not. */
#include <stdio.h>

#define NI __attribute__((noinline))

double modf(double, double *);

int g;

/* global_sl_fwd: `g = 1` was forwarded over the call */
static NI int log(int x)
{
    g = x;
    return x + 1;
}

NI int f_log(int x)
{
    g = 1;
    int r = log(x);
    return g * 100 + r;
}

/* dse: the void call was deleted */
static NI void isnan(int x)
{
    g = x;
}

NI int f_isnan(int x)
{
    g = 1;
    isnan(x);
    return g;
}

/* pure_call_cse: the second call reused the first */
NI int __aeabi_fsub(int x)
{
    g = g + x;
    return g;
}

NI int f_fsub(int a)
{
    int r1 = __aeabi_fsub(a);
    int r2 = __aeabi_fsub(a);
    return r1 * 10 + r2;
}

/* ssa:dce: a call whose result is unused was deleted */
static NI int __tcc_strlen(int x)
{
    g = x;
    return 0;
}

NI int f_strlen(int x)
{
    g = 1;
    int unused_r = __tcc_strlen(x);
    (void)unused_r;
    return g;
}

/* the library's modf writes its integral part through the pointer */
union
{
    int i[2];
    double d;
} u;
double frac;
volatile double v = 3.5;

NI int f_modf(double x)
{
    u.i[1] = 1;
    double r = modf(x, &u.d);
    (void)r;
    return u.i[1];
}

NI int h_modf(double x)
{
    u.i[1] = 1;
    frac = modf(x, &u.d);
    return u.i[1];
}

int main(void)
{
    printf("%d\n", f_log(5));      /* 506 */
    printf("%d\n", f_isnan(5));    /* 5 */
    g = 0;
    printf("%d\n", f_fsub(2));     /* 24 */
    printf("%d\n", f_strlen(7));   /* 7 */
    int a = f_modf(v), b = h_modf(v);
    printf("%x %x %g\n", a, b, frac); /* 40080000 40080000 0.5 */
    return 0;
}
