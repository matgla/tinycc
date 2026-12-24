/*
 * Copyright (c) 2026 Mateusz Stadnik
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation.
 */
/* Inline atomic: an operand's saved scratch is the result register, and the restore overwrites the result */
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-minline-atomics")
#endif
#define NI __attribute__((noinline))
volatile int V=3; int L;
NI int pr(int *p,int *q,int n){
 int a=V,b=V+1,c=V+2,d=V+3,e=V+4,f=V+5,g=V+6,h=V+7,i=V+8,j=V+9,k=V+10,l=V+11,m=V+12,o=V+13,s=0;
 for(int t=0;t<n;t++){
  int z=0; if(__atomic_compare_exchange_n(p,&z,1,0,0,0)) s+=a; else s+=z;
  int y=0; if(__atomic_compare_exchange_n(q,&y,o,0,0,0)) s+=b; else s+=y;
  a+=b;b+=c;c+=d;d+=e;e+=f;f+=g;g+=h;h+=i;i+=j;j+=k;k+=l;l+=m;m+=o;o+=a; *p=t&1; *q=t&2;
 }
 return s+a+b*3+c*5+d*7+e*9+f*11+g*13+h*15+i*17+j*19+k*21+l*23+m*25+o*27;
}
int main(void){ int v=0,w=0; int r=pr(&v,&w,9); printf("%d\n",r); printf("%d %d\n",v,w); return 0; }
