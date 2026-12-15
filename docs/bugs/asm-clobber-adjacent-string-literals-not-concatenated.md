# An asm clobber written as adjacent string literals ("r" "4") is not concatenated: invalid clobber register 'r'

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-15 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Adjacent string literals are one string literal (C translation phase 6), and GCC takes `"r" REGNO` with
`#define REGNO "4"` as the clobber `"r4"`. tcc reads only the first literal of a clobber and stops with
`invalid clobber register 'r'` at every level. The template and the constraints are read with `parse_mult_str` and
do concatenate.

## Reproducer
`out/e5.c`; ARM asm, output stated:
```c
#include <stdio.h>
#define REGNO "4"
__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("mov r4, #0" : : : "r" REGNO);
  return x;
}
int main(void) { printf("%d\n", f(5)); return 0; }
```

| | output |
|---|---|
| stated; arm-none-eabi-gcc 15.2 -O1 compiles it | `5` |
| tcc -O0, -O1, -O2, -Os | `e5.c:6: error: invalid clobber register 'r'` |

Judge verdict `error` (e5.c).

## Root cause
Pass: none (parser).
source/frontend/tccasm.c `asm_instr`, clobber loop 3060-3078: it requires one `TOK_STR` (3066), passes
`tokc.str.data` of that single token to `asm_clobber` (3068) and calls `next()` once; the following `"4"` token then
ends the loop (not `,`), and `asm_clobber` (source/backend/arch/arm/thumb/arm-thumb-asm.c:1415-1429) rejects `r`.

Missing condition: a clobber is the concatenation of all adjacent string literals, like the template and constraints.

## Regression lock
none

## Likely fix
Read each clobber with `parse_mult_str("string constant")` instead of the single `TOK_STR`.

**Fix complexity:** S
