# After `.file "x"` every string in the same asm is refused ("string constant expected"); `.ident "..."` crashes the compiler

**Status:** ready to verify · **Severity:** rejects valid program, compiler crash · **Found:** 2026-12-13 (review of `asm_parse_directive`) · **Reported by:** claude-opus-5-5 (program, verification)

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

## Fix (ready to verify)

- Problem: `asm_parse_directive` (`source/frontend/tccasm.c`), `case TOK_ASMDIR_file`, cleared
  `PARSE_FLAG_TOK_STR` to read the file name as a raw `TOK_PPSTR` and never set the bit again on any
  path. Every later string of the same asm text then lexed as `TOK_PPSTR`: `.asciz`/`.ascii`/
  `.string` and the flags of `.section` were refused with "string constant expected", and `.ident`
  passed `TOK_PPSTR` to `get_tok_str(tok, NULL)`, which reads the NULL value (SIGSEGV).
- Change: save `parse_flags` before clearing the bit and restore it right after the file-name token
  (and the optional `TOK_PPNUM` before it) has been lexed, so the name is still read raw and every
  token from the next one on lexes as usual. One `parse_flags = saved_parse_flags;` line plus a
  comment; the `skip_to_eol` error path is covered because the restore happens before it.
- Test: `tests/ir_tests/1008_asm_file_directive_keeps_strings.c` — the report's two reproducers
  (`.file` + `.asciz`, `.file` + `.ident`) plus the same root cause on `.section` flags and a
  no-`.file` control block. On the unfixed compiler it FAILS at -O0/-O1/-O2/-Os: the base refuses
  the program ("1008_asm_file.s:4: error: string constant expected", `basecheck` shows
  `base: ERROR` at all four levels — the tool counts only output mismatches as a base failure, and
  a compile rejection never reaches the output comparison; the base rejection was verified directly
  at all four levels). The report's `.ident` crash reproducer (`out/v_file2.c`) gives
  `base rc=139` (SIGSEGV) and `fixed rc=0`. On the fixed compiler it PASSES at all four levels
  (`basecheck` `this tree: PASS` ×4; `pytest -k 1008_asm_file_directive_keeps_strings`: 4 passed).
  Note for `finish.py`: its basecheck line reports "NOT FAILING ON THE BASE" for this test because
  of that ERROR-vs-FAIL blind spot; the test does show the bug on the base, as above.
- Code size: `bench/finish.py` totals -O1 7291260 -> 7291260 (+0), -O2 6215960 -> 6215960 (+0),
  -Os 6055194 -> 6055194 (+0); no function grew (the "new 1" function per level is the new test
  program's own `main()` entering the corpus). The fix is in the assembler frontend, not a pass, so
  nothing an optimisation could keep firing changes.
- Not covered:
  - `docs/bugs/asm-ident-size-numeric-token-segfault.md` (new): `.ident 5` / `.size 5` crash via
    `get_tok_str(tok, NULL)` in `asm_parse_directive` itself — the same missing token-kind check on
    other shapes, verified rc 139 on the base and on this tree (it does not depend on the flag fix);
    reported, not fixed here.
  - `docs/bugs/asm-ite-vmrs-vmsr-numeric-operand-segfault.md` (open): the same
    `get_tok_str(tok, NULL)`-on-numeric-token shape in `arm-thumb-asm.c` (`ite`/`vmrs`/`vmsr`).
  - `docs/bugs/asm-global-non-identifier-segfault.md` (open): `.type 5,@object` crashes through
    `get_asm_sym` → `global_identifier_push` — that report's "other directives that take a symbol
    name should be checked for the same gap" family.

