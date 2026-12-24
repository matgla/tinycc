/* Refix of docs/bugs/asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md: the
 * '+' branch of asm_expr_sum carried the pcrel flag over only when it adopted
 * e2's symbol.  `ro + (0 - .)` -- a symbol plus a PC-relative operand with no
 * symbol of its own -- never picked the flag up and went out as R_ARM_ABS32
 * (the symbol's address instead of sym - .), and `(0 - .) + ro` lost it the
 * other way: the first fix's `pe->pcrel = e2.pcrel` overwrote the left
 * operand's own flag with e2's 0.  The branch now ORs e2.pcrel in
 * unconditionally.  The last line is the finding's own shape,
 * `(ro - .) + (0 - here)`: its word must stay a PC-relative one against ro
 * (sd holds ro - ., what dist gives), not the absolute address of ro.  Two
 * position terms cannot ride one relocation and both reference assemblers
 * reject the shape outright, so what is locked here is the relocation kind
 * (see the report's Fix section).  The host gcc cannot assemble any of these
 * shapes (absolute value minus a section symbol), so the .expect is not from
 * gcc: every line checks itself against dist() and all of them must print 1. */
#include <stdio.h>
const int ro[4] = {1,2,3,4};
__asm__(".section .dsa,\"aw\"\n.globl sa\nsa: .long ro + (0 - .)\n"
        ".section .dsb,\"aw\"\n.globl sb\nsb: .long (0 - .) + ro\n"
        ".section .dsc,\"aw\"\n.globl sc\n.globl sc_here\nsc_here: .long 0\nsc: .long ro + (0 - sc_here)\n"
        ".section .dsd,\"aw\"\n.globl sd\n.globl sd_here\nsd_here: .long 0\nsd: .long (ro - .) + (0 - sd_here)\n"
        ".text\n");
extern int sa, sb, sc, sd, sc_here, sd_here;
__attribute__((noinline)) int dist(const void *p, const void *q){ return (int)((const char*)p - (const char*)q); }
int main(void){
 printf("%d\n", sa == dist(ro, &sa));
 printf("%d\n", sb == dist(ro, &sb));
 printf("%d\n", sc == dist(ro, &sc_here));
 printf("%d\n", sd == dist(ro, &sd));
 return 0;
}