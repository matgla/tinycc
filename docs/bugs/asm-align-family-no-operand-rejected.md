# `.balign`/`.p2align`/`.skip`/`.space` with no operand are refused

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (found while verifying asm-align-omitted-fill-and-max-skip-rejected) · **Reported by:** qwen4-35b-iq4_xs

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