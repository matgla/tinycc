# `.org new-lc, fill` is refused

**Status:** ready to verify · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The optional fill byte of `.org` is not parsed.

## Reproducer
`out/j.c`:

```c
// expect: 255
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        "tab:\n"
        ".org 4, 0xff\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[3]);
  return 0;
}
```

GNU as accepts it (expected `255`). tcc: `error: end of line expected`; judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, `case TOK_ASMDIR_org`: sets `v = 0` and jumps to `zero_pad` without looking for `,`.

Missing condition: `.org` takes an optional fill value.

## Regression lock
none

## Likely fix
Parse `, expr` into `v` before `goto zero_pad`.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `asm_parse_directive`, `case TOK_ASMDIR_org` (source/frontend/tccasm.c), parsed only the position and jumped to `zero_pad` with `v = 0` without looking for `,`, so the optional fill byte of `.org N, fill` was refused with `error: end of line expected`.
- Change: after the position and the backwards check, the case accepts `, expr` and parses it into the fill byte `v` (`asm_int_expr`, the same way `.align`/`.skip`/`.space` parse their fill); without the comma the padding stays zero. Nothing else changed.
- Test: tests/ir_tests/1010_asm_org_fill_argument.c — the report's reproducer unchanged (its `.syntax unified`/`.thumb` are ARM spellings guarded with `#ifdef __arm__` so host gcc can write the `.expect`, the guard tests/ir_tests/1009_asm_macro_default_arguments.c uses), plus the neighbouring shapes: `.org` with no fill and an expression fill. On the unfixed compiler the test fails at every level because the compile is refused (`error: end of line expected` at the two `.org N, fill` lines): `bench/basecheck.py` shows `base: ERROR` at -O0/-O1/-O2/-Os and `this tree: PASS` at all four after the fix. Note: basecheck's closing verdict ("the base passes this test at every level") and finish.py's "NOT FAILING ON THE BASE" line do not count a refused compilation as a failure — for a rejects-valid bug the `base: ERROR` cells are the base failing; the pytest run before the fix showed `4 failed` (compile refused) at all four levels.
- Code size: finish.py: -O1 7293692 -> 7293692 (+0), -O2 6218454 -> 6218454 (+0), -Os 6057684 -> 6057684 (+0); no function grew ("new 1" per level is the new test file's own function, with no baseline entry).
- Not covered: nothing known. The other directives that take a fill byte (`.align`/`.balign`/`.p2align`, `.skip`/`.space`, `.fill`) already parse theirs; docs/bugs/asm-org-thumb-function-symbol-off-by-one.md is a different `.org` defect (symbol position) that this fix does not touch.
