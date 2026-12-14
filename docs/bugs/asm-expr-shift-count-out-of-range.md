# Assembler expression `<<` / `>>` with a count of 64 or more is host-dependent (UB in tcc), GAS gives 0

**Status:** ready to verify · **Severity:** correctness (wrong constant in the assembler, every level) · **Found:** 2026-12-10 (Sonnet review of `asm_expr_prod`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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

## Fix (ready to verify)

- Problem: `asm_expr_prod` (source/frontend/tccasm.c) did `pe->v <<= e2.v` / `pe->v >>= e2.v` on a `uint64_t`
  with an unchecked count: a count >= 64 (including a negative count, which as an unsigned value is above 2^63)
  is UB in C and on the x86_64 host build gave the count mod 64, so `1 << 66` folded to 4 and
  `#(1 << 66) + 5` assembled as 9 instead of GAS's 5.
- Change: both shift cases now check `e2.v >= 64` first: warn "shift count out of range (N is not between 0
  and 63)" (the GAS wording) and yield 0; only counts 0..63 shift. The two sites are the only unchecked shifts
  in the assembler front end (grep for `<<=` / `>>=` in tccasm.c).
- Test: tests/ir_tests/1008_asm_expr_shift_count_out_of_range.c — the report's reproducer unchanged
  (`#(1 << 66) + 5` must give 5), plus the report's `>>` case (`16 >> 66` -> 0), the boundary `1 << 64` -> 0,
  and a valid `1 << 3` -> 9 so a too-broad fix shows. Fails on the unfixed compiler at -O0, -O1, -O2 and -Os
  (got 9, expected 5); passes on the fixed one at all four (bench/basecheck.py).
- Code size: finish.py: -O1 7291260 -> 7291260 (+0), -O2 6215960 -> 6215960 (+0), -Os 6055194 -> 6055194 (+0);
  no function grew. The check is in the assembler front end on constant expressions only, so generated code is
  untouched.
- Not covered: the signed `/` / `%` aside of docs/bugs/asm-expr-signed-div-mod-evaluated-unsigned.md is already
  reported there (it names this shift aside as unshown; this report showed it). Nothing else known: the two
  fixed sites were the only unchecked shifts in the file.
