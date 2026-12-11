# cmp_expr_fold: `g + 1` before and after a call that changes the global `g` is taken for equal

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of tcc_ir_opt_cmp_expr_fold) · **Reported by:** claude-sonnet-5-5

## Summary
`cmp_expr_fold` folds `CMP x,y` to equal when `x = a + c`, `y = b + c` and `a`, `b` are two loads of the same global, although a call or store changed the global between the two loads.

## Reproducer
`out/global_reload_add_fold.c` (-O1, -O2, -Os; -O0 and the hosts agree):

```c
#include <stdio.h>
int g = 1;
__attribute__((noinline)) void gbump(void){ g += 2; }
__attribute__((noinline)) int f(void){
  int a = g; int x = a + 1;
  gbump();
  int b = g; int y = b + 1;
  return x == y;
}
int main(void){ printf("%d\n", f()); return 0; }
```
Expected 0; tcc -O1/-O2/-Os print 1. Also `out/s2.c` (unsigned char/short globals, `x != y` and `x == y`) and `out/r1.c`, `out/r2.c` (`x >= y` folded true).

IR before: `V0 <-- g [LOAD]; V1 <-- V0 ADD #1; CALL gbump; V2 <-- g [LOAD]; V3 <-- V2 ADD #1; CMP V1,V3`. After cmp_expr_fold: CMP is NOP, the result is `#1`.

## Root cause
source/opt/flat/scalar/cmp_expr_fold.c, tcc_ir_opt_cmp_expr_fold, the ADD/SUB fallback, lines 434-451: when both bases `bvr1`, `bvr2` are defined by LOAD/ASSIGN of a non-vreg source (`bsvr1 < 0 && bsvr2 < 0`), line 450-451 sets `is_equal = ir_opt_nonvreg_expr_equal(ir, bs1, bs2)`. That compares the two operands as expressions (same symbol) but never checks that memory was not written between `bd1` and `bd2`. The vreg branch next to it checks `cef_single_def_reaches` for the vreg; the same-source-vreg branch at 444 has the analogous gap for `LOAD` of a vreg pointer (`T***DEREF***`), not reachable from plain C in the IR forms tried because the pointer goes through a fresh temp each time.

Missing condition: no memory write, call or join between the two loads `bd1` and `bd2` (cef_memory_stable_between, as cef_xor_cancel uses).

## Regression lock
none

## Likely fix
In the `bsvr1 < 0 && bsvr2 < 0` and the line-444 branches require `cef_memory_stable_between(ir, bd1 < bd2 ? bd1 : bd2, bd1 < bd2 ? bd2 : bd1, bs)` when the sources are lvalues or loads (a volatile or symref deref); immediates need no check. Note that `cef_memory_stable_between` returns 1 on an inverted range (IR_LEGACY_GAP).

**Fix complexity:** S

## Second way: direct PARAM reload folded across an aliasing store
program from the local review pipeline (qwen3.8-flash-next + qwen4-35b-a3b), 2026-12-08. Shortest hit: `r1_4.c`.

```c
// target: ir_opt_collect_var_read_ids - condition 2 - a direct PARAM read is not recorded, so a write through its address does not invalidate stability
#include <stdio.h>

int f(int x) {
    int *p = &x;
    int a = x;
    *p = 9;
    int b = x;
    return a == b;
}

int main(void) {
    printf("%d\n", f(7));
    return 0;
}
```

Correct: expected `0` (irexec says it `was 0x0`). Wrong: tcc -O1 with `cmp_expr_fold` blamed returns `1` (`returns 0x1`); the supplied outputs do not establish other -O levels.

IR before `cmp_expr_fold` after value_tracking: `0001: V1 <-- P0 [LOAD]`, `0003: T0***DEREF*** <-- #9 [STORE]`, `0004: V2 <-- P0 [LOAD]`, `0005: CMP V1,V2`, `0006: T1 <-- (cond=0x94)`. After `cmp_expr_fold`: `0005: NOP`, `0006: T1 <-- #1 [ASSIGN]`.

Missing condition here: `ir_opt_collect_var_read_ids` condition 2 must record a direct PARAM read, so a write through its address invalidates stability.
