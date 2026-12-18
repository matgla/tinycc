# `ssa:diamond_store_fwd` (`dsf_expr_equal`) ignores fused barrel shifts on `ADD`/`SUB`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `dsf_expr_equal`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`dsf_expr_equal` checks structural equality of base address expressions by comparing `qa->op == qb->op` and recursively comparing `src1` and `src2`, without checking `tcc_ir_barrel_shift_at(ir, qa)` or `tcc_ir_barrel_shift_at(ir, qb)`. When one `ADD` has a fused `LSL #1` barrel shift (`base + (i << 1)`) and the other does not (`base + i`), `dsf_expr_equal` treats them as the same base address and `ssa:diamond_store_fwd` forwards the arm constant to a load from a different address.

## Reproducer

`out/dsf_barrel.c`:

```c
#include <stdio.h>

__attribute__((noinline))
int f(int c, char *base, int i, int j) {
  char *p = base + i;
  char *q = base + (i << 1);
  if (c) {
    ((int *)p)[j] = 11;
  } else {
    ((int *)q)[j] = 11;
  }
  return ((int *)q)[j];
}

int main(void) {
  int a[16] = {0};
  a[2] = 77;
  printf("%d\n", f(1, (char *)a, 4, 1));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `0` |
| tcc -O0 | `0` |
| tcc -O1, -O2, -Os | `11` |
| tcc -O1, `irexec` (`TCC_DISABLE_PASS=ssa:diamond_store_fwd`) | `0` |

IR around `ssa:diamond_store_fwd` at `-O1`:
- `0000: T8 <-- P1 ADD P2` (no barrel shift)
- `0001: T9 <-- P1 ADD P2` (barrel shift `LSL #1` in `ir->barrel_shifts`)
- `0006: T8 <-- #11 STORE_INDEXED P3`
- `0010: T9 <-- #11 STORE_INDEXED P3`
- `0013: T7 <-- T9 LOAD_INDEXED P3` is rewritten to `0013: T7 <-- #11 [ASSIGN]`.

## Root cause

Pass: `ssa:diamond_store_fwd`, `source/opt/ssa/memory/diamond_store_fwd.c:98-132` (`dsf_expr_equal`).

`dsf_expr_equal` compares two defining instructions without comparing their side-table barrel shift annotations, and when `a_def != b_def` with a fused shift on `src2`, `ADD`/`SUB` have different semantics (and `ADD` with a barrel shift is not commutative).

Missing condition: **two instructions compare equal only if `tcc_ir_barrel_shift_at(ir, qa) == tcc_ir_barrel_shift_at(ir, qb)`, and an instruction with a nonzero barrel shift is not treated as commutative**.

## Regression lock

none

## Likely fix

In `dsf_expr_equal` (`source/opt/ssa/memory/diamond_store_fwd.c:100`), reject if `tcc_ir_barrel_shift_at(ir, qa) != tcc_ir_barrel_shift_at(ir, qb)`, and clear `commutative` when `tcc_ir_barrel_shift_at(ir, qa) != 0`.

**Fix complexity:** S
