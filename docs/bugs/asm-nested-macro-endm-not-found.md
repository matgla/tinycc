# A `.macro` defined inside a `.macro` body ends the outer macro at the inner `.endm`

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-13 (review of `asm_parse_directive`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
GNU as nests macro definitions: each `.endm` closes the innermost open `.macro`. tcc collects the body up to the first
`.endm`, so the rest of the outer body is assembled as ordinary text, where `\arg` is a stray backslash.

Sibling of asm-nested-rept-endr-not-found.md (the same missing depth count in the `.rept` loop, another loop).

## Reproducer
`out/v_nmac.c`:
```c
// expect: 5 6
#include <stdio.h>
__asm__(".macro outer a\n"
        ".macro inner b\n"
        ".byte \\b\n"
        ".endm\n"
        ".byte \\a\n"
        ".endm\n"
        ".data\n"
        ".global nm\n"
        "nm: outer 5\n"
        "inner 6\n"
        ".text\n");
extern unsigned char nm[];
int main(void)
{
  printf("%d %d\n", nm[0], nm[1]);
  return 0;
}
```

| | result |
|---|---|
| expected (GNU as: `.data` = `05 06`) | `5 6` |
| tcc, every level (the assembler does not depend on it) | `error: stray '\' in program` |

Judge verdict: `error`.

## Root cause
Pass: none (integrated assembler). `source/frontend/tccasm.c:asm_parse_directive`, `case TOK_ASMDIR_macro`, line 883:
`while (next(), tok != TOK_ASMDIR_endm)` counts no nested `.macro`.

Missing condition: the body ends at the `.endm` that matches this `.macro`.

## Regression lock
none

## Likely fix
Count depth while collecting: `.macro` increments it, `.endm` decrements it, and the body ends when it would go below
zero. The expansion already assembles an inner `.macro` as a definition; it keeps `\x` when `x` is not one of its own
arguments.

**Fix complexity:** S
