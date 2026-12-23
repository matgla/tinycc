/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* loop_const_sim zero-extended f2uiz / d2uiz into the 32-bit value it compares
 * sign-extended. */
#include <stdint.h>
#include <stdio.h>
#include <stdio.h>

#define main main_0
#define test_f2uiz_clean test_f2uiz_clean_0

__attribute__((noinline))
int test_f2uiz_clean(void) {
    float x = 3000000000.0f;
    double d = 3000000000.0;
    unsigned int u = 0;
    unsigned int ud = 0;
    int cnt = 0;
    unsigned int target = 3000000000u;
    for (int i = 0; i < 4; i++) {
        u = (unsigned int)x;
        if (u == target + (unsigned int)(i * 256)) cnt++;
        if (u >= 3000000000u) cnt += 10;
        x += 256.0f;
    }
    for (int i = 0; i < 4; i++) {
        ud = (unsigned int)(d + (double)i);
        if (ud == 3000000000u + (unsigned int)i) cnt += 100;
        if ((ud >> 31) != 0) cnt += 1000;
    }
    return cnt + (int)(u - 3000000000u) + (int)(ud - 3000000000u);
}

int main(void) {
    printf("%d\n", test_f2uiz_clean());
    return 0;
}
#undef main
#undef test_f2uiz_clean

int main(void) {
  main_0();
  return 0;
}
