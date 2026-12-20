#include <stdio.h>
static int ret_label(int x) { void *p = x ? (void *)(long)&&a : (void *)(long)&&b; goto *p; a: return 1; b: return 2; }
__attribute__((noinline)) static int w1(void) { return ret_label(1); }
__attribute__((noinline)) static int w0(void) { return ret_label(0); }
int main(void) { printf("%d %d\n", w1(), w0()); return 0; }
