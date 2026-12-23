/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* tail_recursion turns recursion into a loop in a function that calls library `setjmp` */
#include <stdio.h>
#include <setjmp.h>
#define NI __attribute__((noinline))
static jmp_buf env;
NI void jump(int n){ if(n==0) longjmp(env,1); }
NI int f(int n,int k,int a,int b,int c,int d,int e,int g,int h,int i,int j,int l){
  if(n==k){ if(setjmp(env)) return n+a*2+b*3+c*5+d*7+e*11+g*13+h*17+i*19+j*23+l*29; }
  jump(n);
  if(n==0) return 5;
  return f(n-1,k,a+1,b+2,c+3,d+4,e+5,g+6,h+7,i+8,j+9,l+10);
}
int main(void){ printf("%d\n", f(6,3,1,2,3,4,5,6,7,8,9,10)); return 0; }
