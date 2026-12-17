#include <stdio.h>
__asm__(".data\n.size qq, 4\nqq: .long 3\n.globl qq\n.text\n");
extern int qq;
int main(void) { printf("%d\n", qq); return 0; }