# `.macro m a, b=2` is refused

**Status:** ready to verify · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Default values of macro parameters (and likewise `:req`) are not parsed.

## Reproducer
`out/k.c`:

```c
// expect: 2
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".macro emit a, b=2\n"
        ".byte \\a, \\b\n"
        ".endm\n"
        ".data\n"
        ".global tab\n"
        "tab:\n"
        "emit 1\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[1]);
  return 0;
}
```

GNU as accepts it (`.data` = `01 02`, expected `2`). tcc: `error: argument name expected`; judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, `case TOK_ASMDIR_macro` (lines 867-877) reads only bare identifiers; the expansion in `tcc_assemble_internal` requires every argument: `.macro m a,b` called as `m 1` is refused too ("not enough arguments for macro 'm'"), where GNU as passes an empty `b`.

Missing condition: a parameter may carry a default or qualifier, and an argument may be omitted.

## Regression lock
none

## Likely fix
Store defaults in `AsmMacro` and use them (or an empty token list) for omitted arguments; an error only for a `:req` one.

**Fix complexity:** M

## Fix (ready to verify)

- Problem: `asm_parse_directive`, `case TOK_ASMDIR_macro` read the parameter list as
  bare identifiers only, so `b=2` stopped at the `=` with `error: argument name expected`
  and `b:req` at the `:`; and the macro expansion in `tcc_assemble_internal` refused a
  call that gave fewer arguments than the macro declares (`not enough arguments for macro
  'm'`), where GNU as passes the parameter's default value or an empty argument.
- Change: `AsmMacro` keeps, per parameter, the token string of its default value
  (`defs[]`, NULL when it has none) and a required flag (`req[]`). The parameter list
  parses `name`, then the GAS attributes `:req` / `:!req` / `:novar` (any other attribute
  is named in an error), then `=default` up to the next `,` or end of line. At the call an
  omitted argument takes its default's tokens, or an empty argument when it has none; only
  a `:req` parameter is an error to omit (`required argument 'b' of macro 'rq' is missing`).
  A default's token string is the macro's own: it is not freed with the call's arguments
  and is freed with the macro in `asm_macros_free`.
- Test: tests/ir_tests/1009_asm_macro_default_arguments.c (fails on the unfixed compiler at
  -O0, -O1, -O2 and -Os). basecheck prints `base: ERROR`, not `FAIL`, because the unfixed
  compiler refuses the file and there is no output to compare; the run itself shows it:
  `26: error: argument name expected`, `37: error: argument name expected`,
  `50: error: not enough arguments for macro 'tail3'`, `77: error: argument name expected`
  (4 failed) before the fix, and `4 passed` after it. The empty-middle-argument case
  (`mid4 2,,4`) is in the test as the shape that already assembled: it still does.
- Code size: finish.py — -O1 7292488 → 7292488 (+0, +0.000%), -O2 6217250 → 6217250
  (+0.000%), -Os 6056480 → 6056480 (+0.000%); smaller 0, bigger 0, no function grew
  (the change is in the integrated assembler only). IR suite: 19818 passed, 201 skipped,
  2 xfailed (the two xfails fail in the unchanged tree); golden IR ok; ASan + LSan suite
  19743 passed, 265 skipped, 2 xfailed.
- Not covered: `:vararg` is parsed as an attribute name but not implemented (the call
  cannot hand one parameter the rest of the line) — docs/bugs/asm-macro-vararg-attribute-unsupported.md.
  A `\arg` that touches other text in the body is substituted as tokens, not as text, so
  `.byte 5\b` with `b=2` is refused where GNU as gives `.byte 52` —
  docs/bugs/asm-macro-argument-not-concatenated-with-adjacent-text.md.
  A `\arg` inside a default value (`b=\a`) is a stray character, because the parameter list
  is not read with `PARSE_FLAG_ACCEPT_STRAYS` as the body is —
  docs/bugs/asm-macro-default-value-backslash-argument-rejected.md.
  All three also fail in the unchanged compiler.
