#include <stdio.h>
#include <stdint.h>

/* docs/bugs/asm-popsection-wrong-section-prev-pointer-not-stack.md:
 * `.popsection` read `cur_text_section->prev`, the saved pointer of whatever
 * section is current, instead of the section saved by the most recent
 * `.pushsection`. A `.section` switch between a push and its pop moves the
 * saved value away from the current section (or leaves it at an older one), so
 * the pop goes to the wrong section. */

/* reproducer (out/p4.c), unchanged. The pop after the `.section .sa` switch
 * returns to .sb, where b0 is: the distance is 4. The unfixed compiler reads
 * .sa->prev (= .data), puts b1 in .data and prints a negative gap. */
__asm__(".data\n"
        ".pushsection .sa,\"aw\"\n"
        ".section .sb,\"aw\"\n"
        ".global b0\n.balign 4\nb0: .long 10\n"
        ".pushsection .sc,\"aw\"\n"
        ".long 99\n"
        ".section .sa,\"aw\"\n"
        ".popsection\n" /* GNU as: back to .sb */
        ".global b1\nb1: .long 11\n"
        ".text\n");
extern int b0, b1;

/* the same defect where the unfixed compiler still assembles something: the
 * saved stack is .data (.p1 push), .p1 (.p2 push), .p1 (.p3 push), so both
 * pops return to .p1 and x1 continues x0. The unfixed pop #2 reads .p1->prev,
 * which the .p1 push left at .data, and writes x1 into .data next to m0. */
__asm__(".data\n"
        ".global m0\n.balign 4\nm0: .long 50\n"
        ".pushsection .p1,\"aw\"\n"
        ".global p0\n.balign 4\np0: .long 111\n"
        ".pushsection .p2,\"aw\"\n"
        ".global q0\n.balign 4\nq0: .long 222\n"
        ".section .p1,\"aw\"\n"
        ".pushsection .p3,\"aw\"\n"
        ".global r0\n.balign 4\nr0: .long 333\n"
        ".popsection\n" /* back to .p1, which the .p3 push saved */
        ".global x0\nx0: .long 112\n"
        ".popsection\n" /* back to .p1, which the .p2 push saved */
        ".global x1\nx1: .long 51\n"
        ".text\n");
extern int m0, p0, q0, r0, x0, x1;

/* the shape that is already correct and the fix must keep: two different
 * sections pushed, two pops unwinding them, no `.section` in between. */
__asm__(".data\n"
        ".global m1\n.balign 4\nm1: .long 70\n"
        ".pushsection .d1,\"aw\"\n"
        ".global d0\n.balign 4\nd0: .long 130\n"
        ".pushsection .d2,\"aw\"\n"
        ".global e0\n.balign 4\ne0: .long 140\n"
        ".popsection\n" /* back to .d1 */
        ".global d1\nd1: .long 131\n"
        ".popsection\n" /* back to .data */
        ".global m2\nm2: .long 71\n"
        ".text\n");
extern int m1, m2, d0, d1, e0;

__attribute__((noinline)) int gap(int *a, int *b)
{
  return (int)((uintptr_t)b - (uintptr_t)a);
}

int main(void)
{
  printf("%d\n", gap(&b0, &b1));
  printf("%d\n", b1);
  printf("%d\n", gap(&x0, &x1));
  printf("%d\n", gap(&p0, &x0));
  printf("%d\n", gap(&m0, &x1) != 4);
  printf("%d %d %d %d\n", p0, q0, r0, x1);
  printf("%d %d\n", gap(&d0, &d1), gap(&m1, &m2));
  printf("%d %d %d\n", m1, d1, e0);
  return 0;
}
