# A `.macro` defined inside a `.macro` body ends the outer macro at the inner `.endm`

**Status:** ready to verify · **Severity:** rejects valid program · **Found:** 2026-12-13 (review of `asm_parse_directive`) · **Reported by:** claude-opus-5-5 (program, verification)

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

## Fix (ready to verify)

- Problem: `asm_parse_directive`'s `case TOK_ASMDIR_macro` collected the body with
  `while (next(), tok != TOK_ASMDIR_endm)`, stopping at the first `.endm` with no nesting depth, so a `.macro`
  defined inside a `.macro` body ended the outer macro at the inner `.endm` and left the rest as stray `\arg` text.
- Change: `source/frontend/tccasm.c` — the body-collection loop now counts a `depth`: a `TOK_ASMDIR_macro` token
  increments it, a `TOK_ASMDIR_endm` token decrements it while `depth > 0`, and the loop runs while
  `tok != TOK_ASMDIR_endm || depth > 0`, so the body ends only at the `.endm` that would take the depth below zero
  (the matching one). The inner `.macro` is kept in the body as a raw definition and assembled as one on expansion,
  which already worked.
- Test: tests/ir_tests/1010_asm_nested_macro_endm.c — the report's reproducer unchanged (`.data` = `05 06`), plus an
  inner macro invoked from inside the same body, and a three-level nesting. Fails on the unfixed compiler at every
  level (`error: stray '\' in program`, compile rejected); passes at -O0/-O1/-O2/-Os on the fixed one. basecheck
  reports `base: ERROR` at each level because the base rejects the file outright (no output to compare); the base
  failure is shown by hand: base rc=1 with three `stray '\'` diagnostics, fixed rc=0.
- Code size: -O1 7293692 -> 7293692 (+0), -O2 6218454 -> 6218454 (+0), -Os 6057684 -> 6057684 (+0); no function
  grew (finish.py: "no function grew"; the one "new" function is the new test program's `main`). The change is in the
  assembler frontend, which code size does not measure.
- Not covered: the sibling missing-depth-count in the `.rept` loop (`case TOK_ASMDIR_rept`, same function) is
  already reported as asm-nested-rept-endr-not-found.md and is not fixed here.
