# cmp_expr_fold: `x + 1` before a loop equals `x + 1` inside it although the loop changes x

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `ir_opt_pure_def_equal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Two reads of the same multiply-defined VAR/PARAM are taken as one value when the textually nearest definition is the same (or there is none). A redefinition placed after the second read reaches it through the back-edge.

## Reproducer
`out/p1.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x, int n)
{
  int a = x + 1;
  int c = 0, i = 0;
  do {
    int b = x + 1;
    if (a == b) c++;
    x++;
  } while (++i < n);
  return c;
}
int main(void) { printf("%d\n", f(3, 5)); return 0; }
```

| run | output |
|---|---|
| hosts (expected) | `1` |
| tcc -O0 | `1` |
| tcc -O1, -O2, -Os | `5` |
| tcc -O1, TCC_DISABLE_PASS=cmp_expr_fold | `1` |

Also `out/p3.c` (goto loop, MUL: want 41, got 5), `out/q4.c` (local, not a parameter: want 1, got 5), `out/r2.c` (`x < y` values: want 1, got 5).
Pass: `cmp_expr_fold` (the caller of `ir_opt_pure_def_equal`); with `TCC_DISABLE_PASS=cmp_expr_fold` -O1 prints the expected value again (verified with tcc_run).

## Root cause
Pass: cmp_expr_fold (source/opt/flat/scalar/cmp_expr_fold.c:368 calls `ir_opt_pure_def_equal`).
IR at -O1 (p1): `0: V0 <-- P0 ADD #1; 3: V3 <-- P0 ADD #1; 4: NOP (was the CMP); ... 10: P0 <-- T2 [STORE]; ... 14: JMP to 3`.
From reading the code (inference): source/opt/util/expr_equal.c, `ir_opt_pure_expr_equal_impl` lines 437-444: `a_def_idx == b_def_idx` (both -1 for a parameter, line 441) returns equal before the single-def test at line 446. `tcc_ir_find_defining_instruction` walks backwards in text only. The non-lvalue vreg read gets no `ir_opt_pure_def_memory_stable` check at line 191.

Missing condition: a vreg named by both expressions must hold one value at both reads on every path, not only have the same textually preceding definition.

## Regression lock
none

## Likely fix
Accept equal vregs only when the vreg has at most one definition counting the entry value of a parameter (a parameter: no definition at all; others: exactly one, which reaches both reads).

**Fix complexity:** S
