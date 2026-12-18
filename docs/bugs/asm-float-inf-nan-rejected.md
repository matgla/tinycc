# `.float` / `.single` rejects `inf`, `-inf`, and `nan` with `constant expected`

**Status:** open · **Severity:** correctness (valid code rejected) · **Found:** 2026-12-16 (review of `asm_float_value`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`asm_float_value` only passes `TOK_PPNUM` tokens to `strtof`. Because `inf`, `-inf`, and `nan` lex as identifiers (`tok >= TOK_IDENT`), they fall through to the integer expression fallback (`asm_expr`), fail `e.sym` check with `error: constant expected`, and cannot be assembled even though GNU `as` (`arm-none-eabi-as`) accepts `.float inf, -inf, nan`.

## Reproducer
`out/t11a_asm_float_inf_nan.c` (fails at every -O level):

```c
// expect: 1 1 1
#include <stdio.h>
#include <math.h>

__asm__(
    ".data\n"
    ".global finf\n"
    "finf:\n"
    "  .float inf, -inf, nan\n"
    ".text\n"
);

extern float finf[];

int main(void) {
    printf("%d %d %d\n",
           isinf(finf[0]) && finf[0] > 0,
           isinf(finf[1]) && finf[1] < 0,
           isnan(finf[2]));
    return 0;
}
```

Output:
- expected (`arm-none-eabi-as` accepts `.float inf, -inf, nan`): `1 1 1\n`
- `tcc -O0`: compile error `t11a_asm_float_inf_nan.c:11: error: constant expected`

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:1054` (`asm_float_value`): only checks `if (tok == TOK_PPNUM)` before calling `strtof`; identifier tokens `inf` / `infinity` / `nan` (any case) bypass `strtof` and enter `asm_expr` (`tccasm.c:1068-1072`), which treats them as symbol labels and errors.

Missing condition: `asm_float_value` must recognize floating-point special-value identifiers (`inf`, `infinity`, `nan`, case-insensitive) and convert them via `strtof` instead of treating them as symbol names.

## Regression lock
none

## Likely fix
In `asm_float_value`, when `tok >= TOK_IDENT`, check `get_tok_str(tok, NULL)` with `strtof(name, &end)` (or case-insensitive match for `inf`/`infinity`/`nan`) when `*end == '\0'`.

**Fix complexity:** S
