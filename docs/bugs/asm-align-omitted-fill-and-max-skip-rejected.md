# `.p2align 4,,7` / `.balign 8,,7` / `.balign 8,0,7` are refused

**Status:** ready to verify · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The alignment directives accept neither an empty fill argument nor the third (max skip) argument. GCC emits `.p2align N,,M` routinely.

## Reproducer
`out/h.c`:

```c
// expect: 5
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        ".p2align 2,,3\n"
        "tab: .byte 5\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[0]);
  return 0;
}
```

GNU as accepts it (expected `5`). tcc: `error: bad expression syntax [,]`; `.balign 8,0,7`: `end of line expected`. Judge: `error`. Related: a bare `.align` (no operand, valid in GNU as) gives `bad expression syntax` too (GNU as aligns `.byte 1` / `.align` / `.byte 2` to 4).

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, lines 679 and 710-714.

Missing condition: the fill argument may be empty, a third argument limits the padding, and `.align` may have none.

## Regression lock
none

## Likely fix
Parse the optional empty fill and max-skip; skip the padding when it exceeds max-skip.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `asm_parse_directive` in `source/frontend/tccasm.c` refused three shapes GNU as accepts: an empty fill
  argument (`.p2align N,,M`, which GCC emits routinely) and any third max-skip argument (`.balign 8,0,7`) reached
  `asm_int_expr` on `,` (`bad expression syntax [,]`) or left tokens for `expect("end of line")`
  (`end of line expected`), and a bare `.align` with no operand parsed its missing expression the same way.
- Change: in the `.align`/`.balign`/`.p2align` family only (`.skip`/`.space` keep their behaviour): a comma followed
  by `,`/`;`/line end/EOF is an empty fill, i.e. the fill omitted — the padding keeps its default value (zero in
  data, nop in an executable section, the nop rule now also fires for an empty fill); the third argument is parsed
  as max skip, and when `max_skip > 0 && size > max_skip` the padding is suppressed (the address stays unaligned),
  while 0 or a negative value means no limit — the rule GNU as applies (measured on the host x86 gas 2.47 and
  `arm-none-eabi-as` 2.47, including `.balign 8,0,0`/`-1` padding anyway and an empty `.balign 4,,` padding); the
  section's `sh_addralign` is still raised unconditionally, as GAS does even when max skip suppresses the padding.
  A bare `.align` (ARM/ARM64 only, where GAS aligns it to 4 bytes = `.align 2`) defaults `n` to 2 when the
  directive name is followed directly by a line ending.
- Test: tests/ir_tests/1008_asm_align_omitted_fill_max_skip.c — the report's reproducer unchanged, plus the
  fits/exceeds/boundary max-skip cases, the explicit-fill and no-fill neighbours, and an executable-section empty
  fill (nop, flags preserved).  The unfixed compiler refuses to build it at every level (`bad expression syntax
  [,]` on the reproducer, `end of line expected` on the `.balign 8,0,7` shapes — basecheck: `base: ERROR`, this
  tree: PASS); the fixed compiler passes at -O0/-O1/-O2/-Os.  Since the bug is a rejection, the base failure is a
  compile error rather than an output mismatch (bench/TESTS.md: for "rejects valid code" a failed compile fails
  the test).
- Code size: finish.py — -O1 7291260 -> 7291260 (+0, +0.000%), -O2 6215960 -> 6215960 (+0, +0.000%),
  -Os 6055194 -> 6055194 (+0, +0.000%); no function grew.  Suite: 19806 passed, 201 skipped, 2 xfailed; golden
  IR ok; ASan+LSan suite 19731 passed, 265 skipped, 2 xfailed.
- Not covered: `.balign 0` still segfaults the compiler — already reported in
  asm-balign-zero-crashes-compiler.md (same function, the missing `n == 0` check); verified this fix leaves it
  untouched (still rc 139).  The no-operand forms of `.balign`/`.p2align`/`.skip`/`.space`, which GNU as accepts
  as no-ops, are a sibling shape the report does not show: filed as
  asm-align-family-no-operand-rejected.md, not fixed here.
