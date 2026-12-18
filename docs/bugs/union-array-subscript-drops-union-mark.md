# Subscripting a union's array member at a nonzero offset drops `union_member`, letting `ssa:load_cse` CSE across a union store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (group review of `source/ir/gen/put.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

`ir_put_lvalue_reads_pointer` and `ir_put_lvalue_writes_nonpointer` (`source/ir/gen/put.c`) suppress `IROP_AUX_ALIAS_PTR` whenever `sv->union_member` is set so type-based disambiguation (C11 6.5p7) does not cross union punning. For a struct/union member at a nonzero offset on a register base, `unary_member` (`source/frontend/gen/expr/unary.c:996`) re-sets `vtop->union_member = 1` after `gen_op('+')` because `tcc_ir_gen_i` (`source/ir/gen/arith.c:120`) clears `vtop[-1].r = 0` (which wipes bit 13, `union_member` in `source/frontend/svalue.h:90`).

However, `unary_subscript` (`source/frontend/gen/expr/unary.c:1258, 1303`) only sets and restores `ss.via_union` when `tcc_state->yasc` is non-zero. In plain C (`tcc_state->yasc == 0`), subscripting an array member of a union at a nonzero offset (`u->ptrs[1]`, `u->vals[1]`) clears `union_member` during pointer addition, so `tcc_ir_put` marks both the pointer read and the non-pointer store with `IROP_AUX_ALIAS_PTR`. `ssa:load_cse` (`source/opt/ssa/memory/load_cse.c:804-818, 2054`) then spares the pointer load across the non-pointer store to the same union slot and forwards the stale pointer value.

## Reproducer

File: `out/union_arr_sub_cse.c`

```c
#include <stdio.h>

union U {
    int *ptrs[2];
    long vals[2];
};

__attribute__((noinline))
int f(union U *u, int *p)
{
    u->ptrs[1] = p;
    int *a = u->ptrs[1];
    u->vals[1] = 0;
    int *b = u->ptrs[1];
    return (a == p) + (b == NULL);
}

int main(void)
{
    int x = 7;
    union U u;
    printf("%d\n", f(&u, &x));
    return 0;
}
```

| target / level | output |
|---|---|
| gcc -O2, clang -O0 (ASan+UBSan), clang -O2, tcc -O0 | `2` |
| tcc -O1, -O2, -Os | `1` |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:load_cse,ssa:guard_collapse` | `2` |

Judge verdict: `hit` (`"irexec": "ssa:load_cse"`). (`guard_collapse.c:34` also calls `ssa_opt_load_cse(ctx)` directly, so disabling both `ssa:load_cse` and `ssa:guard_collapse` restores `2`.)

IR before `ssa:load_cse` (`-O1`, `f`):
```
0001: P0 <-- P1 STORE_INDEXED #4
0002: T1 <-- P0 LOAD_INDEXED #4
0003: T6 <-- T1 [LOAD]
0004: P0 <-- #0 STORE_INDEXED #4
0005: T2 <-- P0 LOAD_INDEXED #4
0006: T7 <-- T2 [LOAD]
```
IR after `ssa:load_cse`:
```
0001: P0 <-- P1 STORE_INDEXED #4
0002: T1 <-- P0 LOAD_INDEXED #4
0003: T6 <-- T1 [LOAD]
0004: P0 <-- #0 STORE_INDEXED #4
0005: T2 <-- T1 [ASSIGN]
0006: T7 <-- T2 [LOAD]
```

## Root cause

Pass: `ssa:load_cse` (`source/opt/ssa/memory/load_cse.c:804-818, 2054`), triggered by `source/frontend/gen/expr/unary.c:1258, 1303` (`unary_subscript`) and `source/ir/gen/arith.c:120` (`tcc_ir_gen_i`).

Missing condition: `unary_subscript` must preserve `vtop[-1].union_member` across pointer-index addition (`gen_op('+')` / `tcc_ir_gen_i`) in C mode too (not only when `tcc_state->yasc` is set), or `gen_op` for `'+'`/`'-'` must propagate `union_member` like `underaligned` (`source/frontend/gen/op/op.c:924, 944`), so every union-array subscript retains `sv->union_member = 1` when `ir_put_lvalue_reads_pointer` (`source/ir/gen/put.c:113`) and `ir_put_lvalue_writes_nonpointer` (`source/ir/gen/put.c:119`) run.

## Regression lock

None.

## Likely fix

In `unary_subscript` (`source/frontend/gen/expr/unary.c:1258`), capture `vtop->union_member` regardless of `tcc_state->yasc` (or in `gen_op` in `source/frontend/gen/op/op.c:922-946`, propagate `union_member` through `'+'`/`'-'` alongside `underaligned` and `sso_reversed` when an array/union provenance enters pointer arithmetic, and keep `unary_subscript` restoring it after `indir()`). Low risk: setting `union_member` conservatively leaves `IROP_AUX_ALIAS_PTR` clear.

**Fix complexity:** S
