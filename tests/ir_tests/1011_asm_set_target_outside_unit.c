/* `.set a, b` (or `a = b`) where `b` is defined OUTSIDE this asm unit -- a C
 * global defined after the asm block, or a label in a later asm unit -- must
 * follow `b`, not become the absolute value 0.  The first fix resolved the
 * pending assignment at the end of the asm unit and folded whatever was left
 * to ABS 0, so an alias of a symbol defined after the block silently became
 * 0 (and an alias of a symbol whose ELF entry is still undefined at the file
 * end -- defined in another object or by the linker script -- lost the
 * link-resolvable UNDEF the old code gave it and became 0 too).  The
 * assignments are now kept until the end of the file.  See
 * docs/bugs/asm-set-to-later-label-evaluates-to-zero.md. */
#include <stdio.h>
#ifdef __arm__

/* case 1: ext_target is declared before the asm block and defined after it:
   at the end of the unit it has no value yet, the file end resolves the
   alias to its final address */
extern int ext_target;
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".set alias_ext, ext_target\n"
        ".global ptr_ext\n"
        "ptr_ext:\n"
        ".long alias_ext\n"
        ".text\n");
int ext_target = 101;
extern int *ptr_ext;

/* case 2: the `name = expr` spelling with a C global defined after the
   block and not declared before it (the target has no symbol at the
   assignment at all) */
__asm__(".data\n"
        "a_eq = ext_eq\n"
        ".global ptr_eq\n"
        "ptr_eq:\n"
        ".long a_eq\n"
        ".text\n");
int ext_eq = 102;
extern int *ptr_eq;

/* case 3: the target is a label in a LATER asm unit of the same file */
__asm__(".data\n"
        ".set alias_unit, b_unit\n"
        ".global ptr_unit\n"
        "ptr_unit:\n"
        ".long alias_unit\n"
        ".text\n");
__asm__(".data\n"
        "b_unit:\n"
        ".long 103\n"
        ".text\n");
extern int *ptr_unit;

#else
static int v_ext = 101, v_eq = 102, v_unit = 103;
int *ptr_ext = &v_ext, *ptr_eq = &v_eq, *ptr_unit = &v_unit;
#endif

static int deref(int *p)
{
  return p ? *p : -1;
}

int main(void)
{
  printf("%d\n", deref(ptr_ext));   /* case 1: 101 */
  printf("%d\n", deref(ptr_eq));    /* case 2: 102 */
  printf("%d\n", deref(ptr_unit));  /* case 3: 103 */
  return 0;
}