/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* `*p = __builtin_setjmp(buf)`: the store after the resume label goes through a pointer register that the longjmp clobbered */
#include <stdio.h>
static void *jb[5];
__attribute__((noinline)) void jump(int n){ if(n) __builtin_longjmp(jb,1); }
__attribute__((noinline)) int g(int n,int *out){
  *out = __builtin_setjmp(jb);
  if(!*out) jump(n);
  return *out+7;
}
int main(void){
  int o=0;
  printf("%d\n", g(1,&o));
  printf("%d\n", o);
  return 0;}
