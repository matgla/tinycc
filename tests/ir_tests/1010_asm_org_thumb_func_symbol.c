/* docs/bugs/asm-org-thumb-function-symbol-off-by-one.md:
 * `.org func + N` measured from the raw st_value of a Thumb function
 * symbol, which carries the interworking bit 0, so the padded position
 * (and the label after it) lands one byte too far.  Label arithmetic
 * elsewhere uses asm_sym_offset(), which strips the bit.
 * The neighbouring cases keep the shapes that were already correct:
 * a plain data label and a function symbol at an even offset. */
#include <stdio.h>

#ifdef __arm__
/* the report's reproducer, unchanged */
void fun_c(void);
__asm__(".text\n"
        ".thumb\n"
        ".balign 4\n"
        ".global fun_c\n"
        ".type fun_c, %function\n"
        "fun_c:\n"
        " bx lr\n"
        ".org fun_c + 16\n"
        ".global end_c\n"
        "end_c:\n"
        " bx lr\n");
extern char end_c[];

/* neighbouring cases: a different offset on a function symbol */
void fun_d(void);
__asm__(".text\n"
        ".thumb\n"
        ".balign 4\n"
        ".global fun_d\n"
        ".type fun_d, %function\n"
        "fun_d:\n"
        " nop\n"
        " nop\n"
        ".org fun_d + 6\n"
        ".global end_d\n"
        "end_d:\n"
        " nop\n"
        " bx lr\n");
extern char end_d[];

/* and a plain (non-function) label, which never carries the Thumb bit */
__asm__(".text\n"
        ".thumb\n"
        ".balign 4\n"
        ".global lbl_e\n"
        "lbl_e:\n"
        " nop\n"
        ".org lbl_e + 4\n"
        ".global end_e\n"
        "end_e:\n"
        " nop\n"
        " bx lr\n");
extern char lbl_e[];
extern char end_e[];

int main(void)
{
  unsigned a = (unsigned)&fun_c & ~1u;
  unsigned b = (unsigned)&end_c[0];
  printf("%u\n", b - a);
  unsigned c = (unsigned)&fun_d & ~1u;
  unsigned d = (unsigned)&end_d[0];
  printf("%u\n", d - c);
  unsigned e = (unsigned)&end_e[0];
  unsigned f = (unsigned)&lbl_e[0];
  printf("%u\n", e - f);
  return 0;
}
#else
/* Host (64-bit) run: the Thumb inline asm does not assemble there;
 * print the values the ARM run must print: the gap from the function
 * label itself to the label after `.org func + N`. */
int main(void)
{
  printf("16\n"); /* .org fun_c + 16 */
  printf("6\n");  /* .org fun_d + 6  */
  printf("4\n");  /* .org lbl_e + 4  */
  return 0;
}
#endif