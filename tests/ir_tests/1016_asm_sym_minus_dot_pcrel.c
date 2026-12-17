/* docs/bugs/asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md: the ARM data
 * directive emitter ignored the pcrel flag, so `sym - .` became an absolute
 * R_ARM_ABS32 word (the symbol's address, or a "non-zero addend" error when a
 * constant was folded in).  The reproducer below is the report's, unchanged.
 * The cases after it keep what must not change: a nonzero constant folded into
 * a PC-relative word (ro - . + 4), a label of the current section still folded
 * to a constant with no relocation (se - .), and a bare symbol still emitted
 * as an absolute word (.long ro). */
#include <stdio.h>
const int ro[4] = {1,2,3,4};
__asm__(".section .dsa,\"aw\"\n.globl sa\nsa: .long (ro - .) + 0\n.section .dsb,\"aw\"\n.globl sb\nsb: .long 0 + (ro - .)\n.section .dsc,\"aw\"\n.globl sc\nsc: .long ro - .\n.text\n");
extern int sa, sb, sc;
__asm__(".section .dsd,\"aw\"\n.globl sd\nsd: .long ro - . + 4\n.section .dse,\"aw\"\n.globl se\nse: .long se - .\n.section .dsf,\"aw\"\n.globl sf\nsf: .long ro\n.text\n");
extern int sd, se, sf;
__attribute__((noinline)) int dist(const void *p, const void *q){ return (int)((const char*)p - (const char*)q); }
int main(void){
 printf("%d\n", sa == dist(ro, &sa));
 printf("%d\n", sb == dist(ro, &sb));
 printf("%d\n", sc == dist(ro, &sc));
 printf("%d\n", sd == dist(ro, &sd) + 4);
 printf("%d\n", se == 0);
 printf("%d\n", sf == (int)(unsigned)ro);
 return 0;
}