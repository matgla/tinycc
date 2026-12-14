# ssa:setif_mask_fold reads `(a < b) | ((a > b) << 1)` as the union of two 0/1 masks: the shift folded into the OR is ignored

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-06 (group review of `source/opt/ssa/scalar/setif_or_taut.c`, programs by GLM-5.4; judged and attributed by claude-opus-5-5) · **Reported by:** GLM-5.4, claude-opus-5-5

## Summary

A compare result shifted left by one and combined with another compare result (`|`, `^`, `&`) is folded as if both
operands were 0/1. The `<< 1` was fused into the OR as a barrel shift on src2 (a side table keyed by the instruction),
which `so_resolve` does not look at. -O1, -O2 and -Os; -O0 is right.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b) {
  int t = (a < b) | ((a > b) << 1);
  return t != 1;
}
int main(void) { printf("%d %d %d\n", f(1, 5), f(5, 1), f(3, 3)); return 0; }
```

Hosts and tcc -O0: `0 1 1`. tcc -O1, -O2, -Os: `0 0 1`. `t` is 1, 2, 0; the pass takes it as the mask of `a != b` (1 for
both 1 and 2), so `f(5, 1)` gives 0. irexec blames `ssa:setif_mask_fold`.

The same with XOR and the shifted operand first (`((a > b) << 1) ^ (a < b)`), with AND (`(a <= b) & ((a >= b) << 1)`,
`t != 0`), and with `(a <= b) | ((a < b) << 1)`; GLM wrote eight programs of this shape, all hits.

## Root cause

`source/opt/ssa/scalar/setif_or_taut.c`, `so_resolve` (232), the OR/AND/XOR branch (247-263): it checks that neither
operand is an lvalue and that both resolve to booleans, then combines the masks. It does not check
`tcc_ir_barrel_shift_at(ir, q)` on the combining instruction. The guard exists for compares (`so_cmp_annotated`, 152,
"a barrel shift folded into src2 ... None of them travels with the operands"), not for the OR/AND/XOR that `so_resolve`
walks through.

Missing condition: **the combining instruction carries no barrel-shift annotation** (its src2 is the operand as written).

## Regression lock

None.

## Likely fix

Not tried. In `so_resolve`, return `so_fail()` when `tcc_ir_barrel_shift_at(ir, q) != 0` (or reuse `so_cmp_annotated`'s
check under a name that covers both). Cheap and local.

**Fix complexity:** S
