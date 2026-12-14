#include <stdio.h>

/* docs/bugs/asm-file-directive-breaks-later-strings.md: `.file "x"` cleared
 * PARSE_FLAG_TOK_STR and never restored it, so every later string in the same
 * asm text lexed as TOK_PPSTR instead of TOK_STR: `.asciz` was refused with
 * "string constant expected", the flags of `.section` likewise, and `.ident`
 * passed TOK_PPSTR to get_tok_str(tok, NULL) and crashed the compiler. */

/* the report's first reproducer (out/v_file.c): after `.file`, `.asciz` must
 * still see a string constant. The unfixed compiler refuses the program at
 * every -O level. */
__asm__(".file \"1008_asm_file.s\"\n"
        ".data\n"
        ".global str_1008_file\n"
        "str_1008_file: .asciz \"ab\"\n"
        ".text\n");

/* the report's second reproducer (out/v_file2.c): after `.file`, `.ident`
 * must not crash the compiler. */
__asm__(".file \"1008_asm_file2.s\"\n"
        ".ident \"GCC\"\n");

/* the same root cause on `.section`: its flags are a string constant too. */
__asm__(".file \"1008_asm_file3.s\"\n"
        ".section .rodata_1008,\"a\"\n"
        ".global str_1008_sec\n"
        "str_1008_sec: .asciz \"ef\"\n"
        ".text\n");

/* neighbouring case the fix must keep: strings without a preceding `.file`
 * assemble exactly as before. */
__asm__(".data\n"
        ".global str_1008_plain\n"
        "str_1008_plain: .asciz \"cd\"\n"
        ".text\n");

extern char str_1008_file[];
extern char str_1008_sec[];
extern char str_1008_plain[];

int main(void)
{
  printf("%s\n", str_1008_file);
  printf("%s\n", str_1008_sec);
  printf("%s\n", str_1008_plain);
  printf("1\n");
  return 0;
}