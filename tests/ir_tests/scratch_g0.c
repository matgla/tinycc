#include <stdio.h>
__attribute__((noinline)) int wm0(int x){ struct {int a,b;} p = {1,2}; __asm__ volatile("movs r0, #7\n\tstr r0, %0" : "=m"(p.a) : : "r0"); return p.a; }
__attribute__((noinline)) int wm1(int x){ struct {int a,b;} p = {x,2}; __asm__ volatile("movs r0, #7\n\tstr r0, %0" : "=m"(p.a) : : "r0"); return p.a; }
__attribute__((noinline)) int rw0(int x){ struct {int a,b;} p = {x,2}; __asm__ volatile("ldr r0, %0\n\tadds r0, #1\n\tstr r0, %0" : "+m"(p.a) : : "r0"); return p.a; }
int main(void){ printf("%d %d %d\n", wm0(1), wm1(5), rw0(5)); return 0; }
