/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* A static function named only through a yasc token alias or constexpr function is dropped at -O1 and up */
// expect: 7
extern int printf(const char *, ...);
#pragma yasc
static int sub(int a, int b) { return a - b; }
alias int f(int a, int b) = sub;
int main(void) { printf("%d\n", f(10, 3)); return 0; }
