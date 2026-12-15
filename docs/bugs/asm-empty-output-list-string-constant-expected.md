# asm("text" : ) with an empty output list before ')' is refused: string constant expected

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-14 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC accepts an asm statement whose output list is empty and closed at once, `asm volatile("nop" : );`. tcc stops
with `error: string constant expected` at every level. The same empty list before a second `:` (`asm("nop" : : "r"(x))`)
and an empty input list before `)` (`asm("" : "=r"(y) : )`) are accepted.

## Reproducer
`out/emptyout.c` (also `out/e2.c`); ARM asm, so the output is stated (`// expect: 5`):
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("nop" : );
  return x;
}
int main(void) { printf("%d\n", f(5)); return 0; }
```

| | output |
|---|---|
| stated; arm-none-eabi-gcc 15.2 -O1 compiles it | `5` |
| tcc -O0, -O1, -O2, -Os | `emptyout.c:5: error: string constant expected` |

Judge verdict `error`; -O1 rerun with `tcc_run`, same error.

## Root cause
Pass: none (parser).
source/frontend/tccasm.c: `asm_instr` calls `parse_asm_operands(operands, &nb_operands, 1)` for the output list
(line 3046) right after the first `:`, unconditionally. `parse_asm_operands` (2923) returns early only when
`tok == ':'` (line 2929); with `tok == ')'` it goes on to `parse_mult_str("string constant")` (2949) and fails. The
input list call (3054) is guarded by `tok != ')'` (3051).

Missing condition: the output list may be empty and followed directly by `)`.

## Regression lock
none

## Likely fix
Make `parse_asm_operands` return when `tok == ')'` as well as `':'` (or guard the output-list call at 3046 with
`tok != ')'` as the input list is guarded).

**Fix complexity:** S
