# `.macro` does not substitute `\arg` inside a string: the literal text is assembled

**Status:** open · **Severity:** correctness (miscompile, silent wrong data at every level) · **Found:** 2026-12-08 (Sonnet review of `tcc_assemble_internal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GAS substitutes `\arg` inside a quoted string of a macro body. tcc substitutes whole tokens only, so the string keeps
`\val`, and its escape processing then turns `\v` into a vertical tab. No diagnostic.

## Reproducer
```c
#include <stdio.h>
#ifdef __arm__
__asm__(".data\n"
        ".global tab\n"
        ".macro name val\n"
        ".asciz \"\\val\"\n"
        ".endm\n"
        "tab:\n"
        "name abc\n"
        ".text\n");
extern char tab[];
#else
char tab[] = "abc";
#endif
int main(void)
{
  printf("%s\n", tab);
  return 0;
}
```

| | output |
|---|---|
| hosts (the expected text; GNU `arm-none-eabi-as` assembles `61 62 63 00` for this macro) | `abc` |
| tcc -O0, -O1, -Os | `\x0bal` |

Judge verdict `o0` (out/str.c). -O1 and -Os run with `tcc_run` give the same. Verified with `arm-none-eabi-as -mcpu=cortex-m33`: `.data` holds `61 62 63 00`.

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:tcc_assemble_internal`, lines 1546-1579: an argument is replaced only where a body token
equals `m->args[i]` (line 1559). A string token is one token, copied unchanged at line 1578. The body is collected in
`asm_parse_directive` (`.macro`) as tokens too.
Missing condition: every `\arg` written in the body, including one inside a string literal, must be replaced.

Same expansion loop as asm-macro-substitutes-bare-identifier.md (which replaces too much: a bare identifier); this
one replaces too little, and a fix of that report (keeping the `\` marker on body tokens) does not reach string tokens.

## Regression lock
None.

## Likely fix
At expansion, rewrite string tokens that contain `\name` of an argument with the argument's spelling (before escape
processing), or keep the macro body as text and substitute textually as GAS does.

**Fix complexity:** M
