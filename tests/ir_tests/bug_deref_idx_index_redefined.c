/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* flat `deref_indexed_fusion` reads the redefined index in the scaled-index form when reassigned between `SHL` and `ADD` */
#include <stdio.h>
#include <stdint.h>

__attribute__((noinline))
int f_shl_redef(int *base, int idx)
{
    uintptr_t off = (uintptr_t)idx * sizeof(int);
    idx = 0;
    if (*(int *)((char *)base + off) == 20)
        return idx + 100;
    return idx + 200;
}

int main(void)
{
    int a[4] = {10, 20, 30, 40};
    printf("%d\n", f_shl_redef(a, 1));
    printf("%d\n", f_shl_redef(a, 2));
    return 0;
}
