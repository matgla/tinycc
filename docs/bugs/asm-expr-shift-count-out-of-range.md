# Assembler expression `<<` / `>>` with a count of 64 or more is host-dependent (UB in tcc), GAS gives 0

**Status:** open · **Severity:** correctness (wrong constant in the assembler, every level) · **Found:** 2026-12-10 (Sonnet review of `asm_expr_prod`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`asm_expr_prod` does `pe->v <<= e2.v` and `pe->v >>= e2.v` on a `uint64_t` with an unchecked count. A count >= 64 is
undefined behaviour in C. On the x86_64 host build of armv8m-tcc the count is taken mod 64, so `1 << 66` gives 4
instead of 0. arm-none-eabi-as warns "shift count out of range (66 is not between 0 and 63)" and yields 0 for
`1<<66`, `1<<64` and `16>>66`.

## Reproducer
`out/g2.c` (judge verdict `o0`, output stated with `// expect:` lines):
```c
#include <stdio.h>
// expect: 5
// expect: 0
__attribute__((noinline)) int sh(int x)
{
  int r;
  __asm__("mov %0, #(1 << 66) + 5" : "=r"(r) : "r"(x));
  return r;
}
int main(void) { printf("%d\n", sh(1)); printf("%d\n", 0); return 0; }
```
| build | first line |
|---|---|
| arm-none-eabi-as (`.word (1<<66)+5` assembled, word read back) | 5 (with the warning) |
| tcc -O0 (judge), -O1, -Os (QEMU, `tcc_run`) | 9 |

The `>>` case (line 364) is the same unchecked shift; GAS gives 0 for `16>>66`; not run through tcc.

## Root cause
Pass: none (assembler front end). `source/frontend/tccasm.c: asm_expr_prod`, lines 360 (`pe->v <<= e2.v`) and 364
(`pe->v >>= e2.v`).
Missing condition: the count `e2.v` must be checked against 64 (result 0, with a warning like GAS) before shifting.
A count above 2^63 (a negative count) is the same case.
(docs/bugs/asm-expr-signed-div-mod-evaluated-unsigned.md mentions this as an unshown aside; this report shows it.)

## Regression lock
none

## Likely fix
`if (e2.v >= 64) pe->v = 0; else pe->v <<= e2.v;` and the same for `>>`, with a "shift count out of range" warning.

**Fix complexity:** S
