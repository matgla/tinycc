# `.macro m a, b=2` is refused

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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
