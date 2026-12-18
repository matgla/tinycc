# `asm_expr_unary` rejects unary `!` (logical NOT) in assembler expressions

**Status:** open · **Severity:** correctness (valid code rejected) · **Found:** 2026-12-16 (review of `asm_expr_unary`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`asm_expr_unary` handles `-` and `~` but has no case for unary `!`, rejecting valid GAS expressions such as `.if !0` with `error: bad expression syntax [!]`. (`arm-none-eabi-as` accepts `!expr` and evaluates it as logical NOT: `!0 == 1`, `!5 == 0`.)

## Reproducer
`out/t19_asm_expr_logical_not.c` (fails at every -O level):

```c
// expect: 1 0
#include <stdio.h>

__asm__(
    ".data\n"
    ".global not_vals\n"
    "not_vals:\n"
    ".if !0\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".if !5\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".text\n"
);

extern int not_vals[2];

int main(void) {
    printf("%d %d\n", not_vals[0], not_vals[1]);
    return 0;
}
```

Output:
- expected (`arm-none-eabi-as` emits `1, 0`): `1 0\n`
- `tcc -O0`: compile error `t19_asm_expr_logical_not.c:19: error: bad expression syntax [!]`

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:460-569` (`asm_expr_unary`): the `switch (tok)` handles `'-'` and `'~'` (lines 513-524) but omits `'!'`, falling into `default` and calling `tcc_error("bad expression syntax [!]")`.

Missing condition: unary `'!'` must be accepted in `asm_expr_unary` on constant operands (`!pe->sym`) and produce `pe->v = !pe->v`.

## Regression lock
none

## Likely fix
Add `case '!':` alongside `'-'` and `'~'` in `asm_expr_unary` (`source/frontend/tccasm.c:513`), computing `pe->v = !pe->v`.

**Fix complexity:** S
