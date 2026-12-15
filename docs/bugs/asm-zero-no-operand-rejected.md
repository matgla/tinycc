# `.zero` with no operand is refused

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-15 (found while fixing asm-align-family-no-operand-rejected) · **Reported by:** Qwen4 35B-A3B Q8_0 (Strata 0.2.31)

## Summary
GNU as accepts `.zero` with the operand omitted entirely (`.zero` on a line
of its own) and treats it as a no-op: 0 bytes emitted.  The host x86 gas 2.47
and `arm-none-eabi-as` 2.47 both accept it (`.data` / `.byte 1` / `.zero` /
`.byte 2` assembles to `01 02`, no padding).  tcc's integrated assembler
refuses it with `bad expression syntax`.  This is the sibling of
asm-align-family-no-operand-rejected.md (fixed: `.balign`/`.p2align`/
`.skip`/`.space` no-operand defaults), which covers the other four spellings
of the same case group and explicitly leaves `.zero` out; a bare `.align` is
covered by asm-align-omitted-fill-and-max-skip-rejected.md (fixed).

## Reproducer
any -O level (the result does not depend on it):

```c
// expect: compile, no output difference
#include <stdio.h>
__asm__(".data\n"
        ".global tab\n"
        "tab:\n"
        ".byte 1\n"
        ".zero\n"
        ".byte 2\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d %d\n", tab[0], tab[1]);
  return 0;
}
```

GNU as: accepted, no bytes emitted, prints `1 2`.  tcc:
`error: bad expression syntax`.  Judge: `error`.

## Root cause
`source/frontend/tccasm.c: asm_parse_directive`: the shared
`TOK_ASMDIR_align/balign/p2align/skip/space/zero` case parses the operand
with `asm_int_expr(s1)` unconditionally; a line ending, `;` or EOF right
after the name is `bad expression syntax`.  The no-operand fix for the other
four spellings special-cases exactly `.balign`/`.p2align`/`.skip`/`.space`
in the new switch; `.zero` keeps falling into the `default:` that re-parses
the (absent) operand, so it still refuses.

## Regression lock
none

## Likely fix
Treat a missing operand as the directive's no-operand default, matching GNU
as: `.zero` emits 0 bytes.  In the no-operand switch of `asm_parse_directive`,
give `TOK_ASMDIR_zero` its own case with `n = 0` instead of letting it fall
into the operand-required `default:`.

**Fix complexity:** S