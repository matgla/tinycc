/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* strcpy from a const char array folds to BLOCK_COPY whose LDM reads an unaligned symbol */
#include <stdio.h>
#include <string.h>
static const char pad[] = "x";
static const char msg[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
__attribute__((noinline)) void a2(void) { char a[100]; strcpy(a, msg); printf("%s\n", a); }
int main(void) { printf("%s\n", pad); a2(); return 0; }
