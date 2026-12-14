# ssa:pure_call_cse takes `a + 1` computed before a loop for `a + 1` computed inside it, though the loop changes `a`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `pcse_match`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

To prove that two ADD temporaries have equal operands, `pcse_vreg_unchanged` looks for writes of the operand only in the index range
between the two ADDs (and for phis of it). A write later in the loop body reaches the second ADD through the back edge.

## Reproducer

`out/loop.c`:

```c
#include <stdio.h>
__attribute__((noinline)) static int sq(int a){return a*a+1;}
__attribute__((noinline)) static int w(int a,int n){int s=0; int t0=a+1; for(int i=0;i<n;i++){ s+=sq(t0)*100+sq(a+1); a+=2;} return s;}
int main(void){printf("%d\n",w(2,4));return 0;}
```

| level | output |
|---|---|
| hosts (judge), tcc -O0 | `4168` |
| tcc -O1 | `4168` |
| tcc -O2, -Os | `4040` |
| tcc -O2, -Os with `TCC_DISABLE_PASS=ssa:pure_call_cse` | `4168` |

Judge verdict `hit` (irexec names `ssa:pure_call_cse`); `out/a2.c` (`hit`) has both reproducers of this pack.

## Root cause

Pass `ssa:pure_call_cse`; `source/opt/ssa/scalar/gvn.c`, `pcse_vreg_unchanged`, lines 1417-1433, called from `pcse_same_value`
line 1471 (reached from `pcse_match`, line 1582). IR before the pass:

```
0001: T10 <-- P0 ADD #1       before the loop
0008: T3 <-- P0 ADD #1        in the loop
0013: P0 <-- P0 ADD #2        after 0008, back to 0003
```

P0 has no phi and no definition in instructions 2..7, so T10 and T3 are called equal; the second call is deleted.
The non-lvalue VREG branch does not lower `*lo`, so the check in `pcse_match` never looks back to instruction 1 either.

Missing condition: a multiply-defined VAR/PARAM operand must not be written on any CFG path between the two reads, including through
a back edge.

## Regression lock

None.

## Likely fix

In `pcse_vreg_unchanged`, accept a vreg that is not a single-definition TEMP only if both positions are in the same basic block, or
if it has no definition anywhere in the function.

**Fix complexity:** S
