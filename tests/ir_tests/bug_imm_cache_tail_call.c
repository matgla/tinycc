/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `imm_cache` survives into the next function after a tail call: constants are read from registers that never got them */
#include <stdio.h>
#define N __attribute__((noinline))
int G, H;
N int id(int a,int b){ return a+b; }
N int r5(void){ return id(100000,100000); }
N void r6(void){ G=100000; H=100000; }
int main(void){ printf("%d\n",r5()); r6(); printf("%d\n",G); printf("%d\n",H); return 0; }
