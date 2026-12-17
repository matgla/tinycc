/* docs/bugs/asm-type-function-then-c-declaration-redefinition.md: a
 * file-scope asm function typed with `.type f, %function` could not be
 * declared afterwards in C: patch_type took the IS_ENUM_VAL bits of
 * VT_ASM_FUNC as "already defined" and reported "redefinition of 'f'",
 * because the label has cleared VT_EXTERN.  Without the `.type` line, or
 * with the declaration first, or with `.type` but no label, it compiled.
 * Cases 1-3 are the bug (the declaration after `.type` + label, in both
 * orders, and an extern redeclaration); cases 4-5 are the neighbouring
 * correct patterns the fix must keep working. */
#include <stdio.h>
#ifdef __arm__

/* case 1: the report's reproducer, unchanged: `.type` before the label */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".text\n"
        ".balign 4\n"
        ".global seven\n"
        ".type seven, %function\n"
        "seven:\n"
        " movs r0, #7\n"
        " bx lr\n");
int seven(void);

/* case 2: the other order: the label first, then `.type` */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".text\n"
        ".balign 4\n"
        ".global eight\n"
        "eight:\n"
        " movs r0, #8\n"
        " bx lr\n"
        ".type eight, %function\n");
int eight(void);

/* case 3: an extern redeclaration of a typed, defined label */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".text\n"
        ".balign 4\n"
        ".global nine\n"
        ".type nine, %function\n"
        "nine:\n"
        " movs r0, #9\n"
        " bx lr\n");
extern int nine(void);

/* case 4: control, no `.type`: the type stays VT_ASM and this compiled */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".text\n"
        ".balign 4\n"
        ".global ten\n"
        "ten:\n"
        " movs r0, #10\n"
        " bx lr\n");
int ten(void);

/* case 5: control, `.type` without a label (VT_EXTERN still set), then a
 * C declaration and definition */
__asm__(".syntax unified\n"
        ".thumb\n"
        ".text\n"
        ".global eleven\n"
        ".type eleven, %function\n");
int eleven(void);
int eleven(void) { return 11; }

#else
int seven(void) { return 7; }
int eight(void) { return 8; }
int nine(void) { return 9; }
int ten(void) { return 10; }
int eleven(void) { return 11; }
#endif

int main(void)
{
  printf("%d\n", seven());
  printf("%d\n", eight());
  printf("%d\n", nine());
  printf("%d\n", ten());
  printf("%d\n", eleven());
  return 0;
}