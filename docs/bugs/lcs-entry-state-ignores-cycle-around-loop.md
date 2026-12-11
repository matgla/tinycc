# ssa:loop_const_sim folds an inner loop with the entry values of its first visit when a cycle around it is not a natural loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `lcs_fold_region`) · **Reported by:** claude-sonnet-5-5

## Summary

`lcs_init_var_state` seeds the simulation from the straight-line code in front of the loop and ignores edges that come from after it
("Back-edge targets don't affect first-iteration state"). That holds only when the loop is the outermost cycle. `lcs_run_outermost`
skips a loop only if an enclosing natural loop is a header. A cycle around it that is irreducible (jump into its middle) or that
contains a label (`goto *p`: `lcs_mark_headers` clears the header flag of such a loop) is no header, so the inner loop is offered
and folded to `V <-- #final` computed from the first-visit values. Wrong code at -O2 and -Os, plain C for the irreducible case.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int k)
{
  int s = 0, c = 0, i;
  if (k) goto B;
  A:
  for (i = 0; i < 4; i++) s += i;
  B:
  c++;
  if (c < 3) goto A;
  return s * 100 + c;
}
int main(void) { printf("%d\n", f(0)); printf("%d\n", f(1)); return 0; }
```

clang (ASan, UBSan), -O2, gcc -O2, tcc -O0/-O1: `1803` and `1203`. tcc -O2 and -Os: **`603` and `603`**. The judge names the pass
`ssa:loop_const_sim`. Second program in the same directory: `out/b2.c` (jump into the cycle by `switch`, `want 5403 3603`, got `1803 1803`).

Computed-goto form, `out/a2.c` (outer `while` with a label `L1` and a never taken `goto *tgt`): want `421 91`, -O2 gives `91 91`.
IR after the pass: `V1 <-- #10 ; V2 <-- #21` where the pre-loop `V1 <-- #0 ; V2 <-- #1` is only the first-visit value.

## Root cause

`source/opt/flat/loop/const_sim.c`, `lcs_init_var_state` 1113-1125 (only jumps at `j < start_idx` count as entries) feeding
`lcs_fold_region` 1775; the missing check is in the candidate selection, `source/opt/ssa/loop/loop_cand.c` `lcs_run_outermost`
(`inner[]` filled from `is_header`) and `lcs_mark_headers` (header 2 cleared when the function has a label block).

Missing condition: the loop's header has no predecessor outside the straight-line code before it (no edge from after the loop or from a cycle that contains it), or the pre-loop value is not taken as the entry value.

## Likely fix

In `lcs_fold_region` (or `lcs_cand_span`): decline when any JUMP/JUMPIF/IJUMP/SWITCH_TABLE outside the span, at index above
`end_idx`, targets an index at or before `start_idx`, or when the CFG has a label block / the header has a predecessor that
is not the preheader and not in the loop. Also mark as `inner` every header inside a cycle that is not a header itself.

**Fix complexity:** S
