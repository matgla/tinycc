/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `try_fold_math_call` folds a user-defined function with an incompatible signature by name */
#include <stdio.h>

__attribute__((noinline)) int sin(int x)
{
    return x + 42;
}

__attribute__((noinline)) static int call_sin(int sel)
{
    if (sel)
        return sin(1);
    return sin(5);
}

int main(void)
{
    printf("s=%d %d\n", call_sin(1), call_sin(0));
    return 0;
}
