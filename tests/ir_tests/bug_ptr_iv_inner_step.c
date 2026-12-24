/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* ptr_iv_exit_subst: a step inside a nested loop dominates the latch but runs
 * more than once per trip. */
#include <stdio.h>
#include <stdio.h>

#define f f_0
#define fill fill_0
#define main main_0
__attribute__((noinline)) void fill(int *a){ for(int k=0;k<40;k++) a[k]=k*3+1; }
__attribute__((noinline)) int f(int n){
  int a[40]; fill(a);
  int *p=a; int i=0; int s=0;
  for(int r=0;r<3;r++){
    i=0;
    do { i++; p++; } while(i<4);
    s+=*p;
  }
  return s+n+(int)(p-a);
}
int main(void){ printf("%d\n",f(5)); return 0; }
#undef f
#undef fill
#undef main

int main(void) {
  main_0();
  return 0;
}
