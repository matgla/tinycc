# ssa:ptr_iv_exit_subst takes a pointer step inside an inner loop for a once-per-iteration step of the outer counter

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of ptr_iv_exit_subst_loop) · **Reported by:** claude-sonnet-5-5

## Summary
For an outer counted loop with a pointer that is stepped inside an inner loop, the pass computes `init + step * outer_trip_count`
as the pointer after the outer loop. The pointer is stepped inner_trips * outer_trips times.

## Reproducer
File: ~/.cache/tinycc-review/batch3/ptr_iv_exit_subst_loop/out/b1.c

```c
#include <stdio.h>
__attribute__((noinline)) void fill(int *a){ for(int k=0;k<40;k++) a[k]=k*3+1; }
__attribute__((noinline)) int f(int n){
  int a[40]; fill(a);
  int *p=a; int i=0; int s=0;
  for(int r=0;r<3;r++){
    i=0;
    do { i++; p++; } while(i<4);
    s+=*p;
  }
  return s+n+(int)(p-a);
}
int main(void){ printf("%d\n",f(5)); return 0; }
```
Output: gcc/clang/tcc -O0: `92`; tcc -O1, -O2, -Os: `83`.
IR after ssa:ptr_iv_exit_subst: `T5 <-- Addr[StackLoc[-152]] SUB Addr[StackLoc[-164]]` (12 bytes, should be 48).

## Root cause
source/opt/ssa/loop/ptr_iv_exit_subst.c: ptr_iv_exit_subst_loop, lines 293-329. Missing condition: the pointer's step is in the
outer loop's own blocks, not in a nested loop. `step_ok` only checks dominance of the latch (an inner-loop step dominates it).

## Regression lock
none

## Likely fix
Reject a step whose block belongs to a loop nested inside `loop` (loop-depth of the step block must equal the loop's depth),
e.g. in piv_step_dominates_latch.

**Fix complexity:** S
