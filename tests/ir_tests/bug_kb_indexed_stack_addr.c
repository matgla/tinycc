/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* known_bits: a call that gets `&local + variable index` does not invalidate the slots' known values */
#include <stdio.h>
__attribute__((noinline)) void bump(int *p, int x) { *p += x; }
__attribute__((noinline)) int f(int i, int x) {
  int t[4] = {10, 20, 30, 40};
  bump(&t[i & 3], x);
  return t[0] + t[1] * 2 + t[2] * 3 + t[3] * 4;
}
int main(void){
  for (int i=0;i<4;i++) printf("%d\n", f(i, 100+i));
  return 0;
}
