# `.balign`/`.p2align`/`.skip`/`.space` with no operand are refused

**Status:** ready to verify · **Severity:** rejects valid · **Found:** 2026-12-13 (found while verifying asm-align-omitted-fill-and-max-skip-rejected) · **Reported by:** qwen4-35b-iq4_xs

## Summary
GNU as accepts the alignment and space directives with the operand omitted
entirely (`.balign`, `.p2align`, `.skip`, `.space` on a line of their own) and
treats each as a no-op: align 1, no bytes skipped.  The host x86 gas 2.47 and
`arm-none-eabi-as` 2.47 both accept them.  tcc's integrated assembler refuses
them with `bad expression syntax`.  A bare `.align` is the sibling case already
covered by asm-align-omitted-fill-and-max-skip-rejected.md (GAS aligns it to
4 bytes, not a no-op); this report is about the other four spellings.

## Reproducer
`out/b.c`, any -O level (the result does not depend on it):

```c
// expect: 1 2
#include <stdio.h>
__asm__(".data\n"
        ".global tab\n"
        "tab:\n"
        ".byte 1\n"
        ".balign\n"
        ".byte 2\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d %d\n", tab[0], tab[1]);
  return 0;
}
```

GNU as: accepted, no padding, prints `1 2`.  tcc:
`error: bad expression syntax`.  Judge: `error`.  Same for `.p2align`,
`.skip` and `.space` with no operand (measured: `la: .byte 1` / `.balign` /
`lb: .byte 2` / `.p2align` / `lc: .byte 3` / `.skip` / `ld: .byte 4` /
`.space` / `le: .byte 5` leaves la..le at 0, 1, 2, 3, 4).

## Root cause
`source/frontend/tccasm.c: asm_parse_directive`: after `next()` on the
directive name, `n = asm_int_expr(s1)` requires an expression unconditionally;
a line ending, `;` or EOF right after the name is `bad expression syntax`.
The bare `.align` fix special-cases only `TOK_ASMDIR_align`; the other four
spellings keep the unconditional parse.

## Regression lock
none

## Likely fix
Treat a missing operand as the directive's no-operand default, matching GNU as:
`.balign`/`.p2align` align 1 (no padding), `.skip`/`.space` skip 0 bytes.
Note `.align` must keep its own default (4 bytes), already fixed.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `source/frontend/tccasm.c: asm_parse_directive` parsed the operand
  of `.balign`/`.p2align`/`.skip`/`.space` unconditionally with
  `asm_int_expr(s1)`; a line ending, `;` or EOF right after the directive
  name was `bad expression syntax`, so valid GNU-as code was refused.
- Change: when the next token ends the line (or EOF), the four spellings now
  take their no-operand default instead of parsing: `.balign` -> align 1 (no
  padding), `.p2align` -> 2^0 = 1, `.skip`/`.space` -> skip 0 bytes.  Bare
  `.align` keeps its ARM 4-byte default (the earlier fix), and every other
  directive in the case group (`.zero`, and `.align` off ARM) keeps the
  operand-required parse, so nothing else changed.  Non-ARM behaviour is
  unchanged apart from the four spellings (gas treats them the same on every
  target; verified with host x86 gas 2.47 and `arm-none-eabi-as` 2.47).
- Test: tests/ir_tests/1012_asm_align_family_no_operand.c — the report's
  reproducer unchanged plus the report's measured la..le case.  On the
  unfixed compiler it fails at every level (-O0, -O1, -O2, -Os): both the
  base and the pre-fix tree refuse the file with `bad expression syntax`
  (verified directly: `$BASE/armv8m-tcc -c -ccompat` prints the error on
  lines 14 and 34).  Note: `bench/basecheck.py` shows this as `base: ERROR`,
  not `base: FAIL` — it classifies a failed compile as ERROR, so its
  "the base passes this test" verdict line is a harness limitation for
  rejects-valid bugs; the ERROR *is* the reproduced bug, and the test PASSes
  on the fixed tree at all four levels.
- Code size: finish.py — `-O1` 7299166 -> 7299166 (+0), `-O2` 6224494 ->
  6224494 (+0), `-Os` 6063688 -> 6063688 (+0); no function grew (the
  "new 1" function per level is the new test's own `main`).  The fix is
  frontend-only; it changes no codegen for programs that compiled before.
- Not covered: a bare `.zero` (no operand) is still refused — the same case
  group, outside this report's four spellings; filed as
  docs/bugs/asm-zero-no-operand-rejected.md.  A bare `.align` off ARM is
  also still refused (the `#else` branch, built by `make x86_64-tcc`; host
  gas treats it as a no-op); filed as
  docs/bugs/asm-align-no-operand-non-arm-rejected.md.