# After `.file "x"` every string in the same asm is refused ("string constant expected"); `.ident "..."` crashes the compiler

**Status:** open · **Severity:** rejects valid program, compiler crash · **Found:** 2026-12-13 (review of `asm_parse_directive`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
The `.file` case switches the lexer flag `PARSE_FLAG_TOK_STR` off to read the file name and never switches it on
again. For the rest of the asm text (or the whole `.s` file) a string is lexed as `TOK_PPSTR`, not `TOK_STR`. `.asciz`, `.ascii`,
`.string` and the flags of `.section` are refused; `.ident` passes the token to `get_tok_str(tok, NULL)`, which
reads the NULL value. `.file "x.c"` is in the header of every `gcc -S` output, and `.ident` at its end.

## Reproducer
`out/v_file.c`:
```c
// expect: ab
#include <stdio.h>
__asm__(".file \"v_file.s\"\n"
        ".data\n"
        ".global str_v\n"
        "str_v: .asciz \"ab\"\n"
        ".text\n");
extern char str_v[];
int main(void)
{
  printf("%s\n", str_v);
  return 0;
}
```
`out/v_file2.c` (crash):
```c
// expect: 1
#include <stdio.h>
__asm__(".file \"v_file2.s\"\n"
        ".ident \"GCC\"\n");
int main(void)
{
  printf("%d\n", 1);
  return 0;
}
```

| | v_file.c | v_file2.c |
|---|---|---|
| expected (GNU as accepts both texts) | `ab` | `1` |
| tcc, every level (the assembler does not depend on it) | `error: string constant expected` | Segmentation fault (rc 139) |

Judge verdict: `error` for both. As `.s` files: `.file "a.s"` / `.section .rodata.x,"a"` gives the same error, and
`.file "a.s"` / `.ident "GCC"` the same crash. Without the `.file` line all of them assemble.

## Root cause
Pass: none (integrated assembler). `source/frontend/tccasm.c:asm_parse_directive`, `case TOK_ASMDIR_file`, line 1020:
`parse_flags &= ~PARSE_FLAG_TOK_STR;` with no restore on any path. `tcc_assemble_internal` sets the flag only once, at
entry (line 1439). The crash: `case TOK_ASMDIR_ident`, line 1051, `get_tok_str(tok, NULL)` with `tok == TOK_PPSTR` (gdb:
SIGSEGV in `get_tok_str` called from `asm_parse_directive`).

Missing condition: the flag must be set again before the token after the file name is read.

## Regression lock
none

## Likely fix
Save `parse_flags` before line 1020 and restore the `PARSE_FLAG_TOK_STR` bit before the `next()` that leaves the file
name (and on the `skip_to_eol` path).

**Fix complexity:** S
