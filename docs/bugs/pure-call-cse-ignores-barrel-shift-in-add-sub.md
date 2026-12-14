# ssa:pure_call_cse takes `a - (b >> 1)` and `a - b` for the same argument: the fused barrel shift is not compared

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `pcse_match`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

Two pure calls whose arguments are different ADD/SUB temporaries are matched by comparing opcode, result type and the two source
operands. A barrel shift fused onto src2 is kept outside the operands and is not compared, so the second call is deleted and the
first result is used for a different argument.

## Reproducer

`out/shift.c`:

```c
#include <stdio.h>
__attribute__((noinline)) static int sq(int a){return a*a+1;}
__attribute__((noinline)) static int u(int a,int b){int p=a-(b>>1); int q=a-b; int r=sq(p)*100; r+=sq(q); return r;}
int main(void){printf("%d\n",u(9,6));return 0;}
```

| level | output |
|---|---|
| hosts (judge), tcc -O0 | `3710` |
| tcc -O1 | `3710` |
| tcc -O2, -Os | `3737` |
| tcc -O2, -Os with `TCC_DISABLE_PASS=ssa:pure_call_cse` | `3710` |

Judge verdict `hit` (irexec names `ssa:pure_call_cse`); `out/a2.c` (`hit`) has both reproducers of this pack.

## Root cause

Pass `ssa:pure_call_cse`; `source/opt/ssa/scalar/gvn.c`, `pcse_same_value`, lines 1479-1493 (reached from `pcse_match`, line 1582).
The IR before the pass shows `T4 <-- P0 SUB P1` and `T5 <-- P0 SUB P1` (the dump hides the shift); after it the second call is a NOP
and T2 is replaced by T1.

Missing condition: the two ADD/SUB instructions must carry the same barrel shift (`tcc_ir_barrel_shift_at`) on src2.

## Regression lock

None.

## Likely fix

Require `tcc_ir_barrel_shift_at(ir, qa) == tcc_ir_barrel_shift_at(ir, qb)` in the condition at line 1479-1482.

**Fix complexity:** S
