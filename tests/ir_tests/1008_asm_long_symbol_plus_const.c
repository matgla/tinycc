/* docs/bugs/asm-long-symbol-plus-constant-rejected.md:
 * `.long sym + 4` (and the GAS-style `ldr r0, =sym + 4`) is ordinary
 * assembler: tables of pointers into an object. ARM's ELF uses REL
 * relocations, so the addend lives in the section word itself while the
 * relocation entry carries 0. The unfixed compiler refuses both with
 * "non-zero addend on REL architecture".
 * The neighbouring cases keep the shapes that were already correct:
 * a plain symbol (addend 0) and a negative addend. */
#include <stdio.h>

/* the report's reproducer, unchanged */
__asm__(".data\n"
        ".balign 4\n"
        ".global tab_x\n"
        "tab_x: .long 11, 22\n"
        ".global ptr_x\n"
        "ptr_x: .long tab_x + 4\n"
        ".text\n");

#ifdef __arm__
/* neighbouring cases the fix must keep */
__asm__(".data\n"
        ".balign 4\n"
        ".global ptr_x0\n"
        "ptr_x0: .long tab_x\n"      /* plain symbol: addend 0 */
        ".global ptr_xm\n"
        "ptr_xm: .long tab_x - 4\n"  /* negative addend */
        ".text\n");
extern int *ptr_x, *ptr_x0, *ptr_xm;

/* the same shape through the GAS-style literal pool: `ldr r0, =expr`
 * puts the value of expr into an inline 32-bit word (the literal path of
 * arm-thumb-asm.c, the other caller of gen_expr32). */
__asm__(".text\n"
        ".global ldr_tab_plus4\n"
        "ldr_tab_plus4:\n"
        "ldr r0, =tab_x + 4\n"
        "bx lr\n");
int *ldr_tab_plus4(void);

int main(void)
{
  printf("%d\n", *ptr_x);                    /* 22: tab_x[1] via .long tab_x + 4 */
  printf("%d\n", *ptr_x0);                   /* 11: plain symbol still resolves */
  printf("%d\n", *(ptr_xm + 1));             /* 11: tab_x[0] via .long tab_x - 4 */
  printf("%d\n", ldr_tab_plus4() == ptr_x);  /* 1: ldr r0, =tab_x + 4 */
  return 0;
}
#else
/* Host (64-bit) run: `.long` words are 32 bits there, so the pointer
 * table cannot be dereferenced; the ARM run checks the real values.
 * Print the same four values the ARM program must print. */
int main(void)
{
  int tab_x[2] = { 11, 22 };
  int *ptr_x = &tab_x[0] + 1;        /* .long tab_x + 4 */
  int *ptr_x0 = &tab_x[0];           /* .long tab_x */
  int *ptr_xm = &tab_x[0] - 1;       /* .long tab_x - 4 */
  printf("%d\n", *ptr_x);
  printf("%d\n", *ptr_x0);
  printf("%d\n", *(ptr_xm + 1));
  printf("%d\n", ptr_x == &tab_x[0] + 1); /* ldr r0, =tab_x + 4 */
  return 0;
}
#endif