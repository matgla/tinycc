# cmp_expr_fold: `*(signed char *)p == *p` (unsigned char) folds to true

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `ir_opt_pure_def_equal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Two dereferences of the same pointer vreg are equal whatever their access width and signedness.

## Reproducer
`out/q1.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(unsigned char *p)
{
  int a = *(signed char *)p;
  int b = *p;
  return a == b;
}
int main(void) { unsigned char v = 200; printf("%d\n", f(&v)); return 0; }
```

| run | output |
|---|---|
| hosts (expected) | `0` |
| tcc -O0 | `0` |
| tcc -O1, -O2, -Os | `1` |
| tcc -O1, TCC_DISABLE_PASS=cmp_expr_fold | `0` |

`out/r3.c` (`short` vs `unsigned short`, `signed char` vs `unsigned`): want `1 0`, got `0 1`.
Pass: `cmp_expr_fold` (the caller of `ir_opt_pure_def_equal`); with `TCC_DISABLE_PASS=cmp_expr_fold` -O1 prints the expected value again (verified with tcc_run).

## Root cause
Pass: cmp_expr_fold (source/opt/flat/scalar/cmp_expr_fold.c:368 calls `ir_opt_pure_def_equal`).
IR after the fold (-O1): `0: T0 <-- P0; 1: V0 <-- T0***DEREF*** [LOAD]; 2: T1 <-- P0; 3: V1 <-- T1***DEREF*** [LOAD]; 4: NOP (was the CMP); 5: T2 <-- #1`.
From reading the code (inference; the dump does not print operand types): source/opt/util/expr_equal.c, the LOAD case (202-205) compares the two address operands with `ir_opt_pure_expr_equal_impl`; at lines 424-449 two vreg operands are compared by `is_lval` and then by their definitions (`T0`, `T1` are both `ASSIGN P0`, so equal via 446-449); `btype` and `is_unsigned` of the lvalue are never compared (the SYMREF branch of `ir_opt_nonvreg_expr_equal` does compare them; its STACKOFF branch omits `is_unsigned`). The LOAD case at lines 202-205 relies on this for "same address + width".

Missing condition: two lvalue operands must have the same access type (btype and signedness).

## Regression lock
none

## Likely fix
After line 425 (or in the LOAD case): if `a.is_lval` and btype or is_unsigned differ, return 0.

**Fix complexity:** S
