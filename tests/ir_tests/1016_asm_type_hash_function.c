/* docs/bugs/asm-type-hash-function-rejected.md:
   `.type sym, #function` (the old ARM assembler spelling) was refused with
   "end of line expected": asm_parse_directive's TOK_ASMDIR_type case only
   skipped '@' and '%'.  The reproducer's #function spelling plus the
   neighbouring prefix spellings the fix must keep working ('@function' is
   deliberately absent: ARM GAS reads '@' as a line comment, so tcc refusing
   it is correct). */
#include <stdio.h>

int seven_v(void);
__asm__(".text\n"
        ".balign 4\n"
        ".global seven_v\n"
        ".type seven_v, #function\n"
        "seven_v:\n"
        " movs r0, #7\n"
        " bx lr\n");

int nine_pct(void);
__asm__(".text\n"
        ".balign 4\n"
        ".global nine_pct\n"
        ".type nine_pct, %function\n"
        "nine_pct:\n"
        " movs r0, #9\n"
        " bx lr\n");

int ten_str(void);
__asm__(".text\n"
        ".balign 4\n"
        ".global ten_str\n"
        ".type ten_str, \"function\"\n"
        "ten_str:\n"
        " movs r0, #10\n"
        " bx lr\n");

int main(void)
{
  printf("%d %d %d\n", seven_v(), nine_pct(), ten_str());
  return 0;
}