/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* The select pass takes an arm away although `goto *p` enters it */
#include <stdio.h>
volatile int sink;
__attribute__((noinline)) int g(int a, int b, int sel){
  static void *tab[1] = {&&B};
  int r = 0;
  if (sel) goto *tab[0];
  r = 3;
  if (a < b) { B: goto D; }
  r += 10;
  sink = r;
  D: r += 1000;
  return r;
}
int main(void){
 for(int a=0;a<3;a++)for(int b=0;b<3;b++)for(int s=0;s<2;s++) printf("%d ",g(a,b,s));
 puts("");return 0;}
