/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Thumb MUL-by-constant + ADD fusion: `t = x*C; t + t` uses the partial product as the base and returns 15x instead of 24x */
#include <stdio.h>
__attribute__((noinline)) int g(int x){ int t=x*12; return t+t; }
int main(void){ printf("%d\n",g(5)); return 0;}
