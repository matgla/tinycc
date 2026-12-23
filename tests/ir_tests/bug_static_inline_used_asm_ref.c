/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A `static inline __attribute__((used))` function is never emitted when all calls are inlined or none appear in C */
#include <stdio.h>

static inline __attribute__((used)) int helper_inl(int x) {
    return x + 7;
}

extern int by_asm_inl(int);
__asm__(".global by_asm_inl\n.set by_asm_inl, helper_inl\n");

__attribute__((noinline)) int run(int a) {
    return helper_inl(a);
}

int main(void) {
    printf("%d\n", run(1));
    printf("%d\n", by_asm_inl(2));
    return 0;
}
