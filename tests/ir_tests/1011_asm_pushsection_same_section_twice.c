#include <stdio.h>
#include <stdint.h>

/* docs/bugs/asm-popsection-wrong-section-prev-pointer-not-stack.md, second
 * symptom (out/p2.c): pushing the same section twice is valid assembly.
 * `push_section` stored the saved section in `Section.prev`, so the second
 * `.pushsection .mydata` overwrote `.mydata->prev` with `.mydata`, the first
 * `.popsection` cleared it and the second found NULL:
 * "error: .popsection without .pushsection" (the unfixed compiler does not
 * assemble this file at all). The pops return to .mydata and then to .text. */
__asm__(".text\n"
        ".pushsection .mydata,\"aw\"\n"
        ".global v1\n.balign 4\nv1: .long 1\n"
        ".pushsection .mydata,\"aw\"\n"
        ".global v2\nv2: .long 2\n"
        ".popsection\n" /* back to .mydata, which the second push saved */
        ".global v3\nv3: .long 3\n"
        ".popsection\n" /* back to .text, which the first push saved */
        ".global v4\nv4: .long 4\n"
        ".text\n");
extern int v1, v2, v3, v4;

__attribute__((noinline)) int gap(int *a, int *b)
{
  return (int)((uintptr_t)b - (uintptr_t)a);
}

int main(void)
{
  printf("%d %d %d %d\n", v1, v2, v3, v4);
  printf("%d\n", gap(&v1, &v2));
  printf("%d\n", gap(&v2, &v3));
  return 0;
}
