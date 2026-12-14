# licm_global_load hoists a global's load out of a loop that an `asm goto` closes from past the loop's last jump

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (function review of the `licm.c` helpers `loop_contains_vla` .. `licm_vreg_touched_elsewhere`) · **Reported by:** GLM-5.4

## Summary

`tcc_ir_hoist_invariant_global_loads` (pass `licm_global_load`) takes a loop from `tcc_ir_detect_loops`: the range
`[header_idx, end_idx]` between the header and the last backward `JUMP`/`JUMPIF`. Its two guards look only at those
instructions: `glh_collect_global_writes` skips every `idx > loop->end_idx`, and the entry scan refuses a loop only when a
`JUMP`/`JUMPIF`/`SWITCH_TABLE`/`IJUMP` outside the range targets the inside. An `asm goto` is none of those. A block past
the last backward jump that stores to the global and then jumps back to the header by `asm goto` is part of the loop, but
neither guard sees it: the global counts as unwritten, its load is placed in front of the header, the `asm goto` lands on
the header past it, and every later iteration reads the old value.

This is the same missing condition as `licm-field-ptr-asm-goto-backedge-outside-range.md`, on a path that report does not
cover: that one is about `tcc_ir_hoist_invariant_field_ptr_loads` (`licm_field_ptr`), this one about the global-load pass,
which runs earlier and is switched off by `TCC_DISABLE_PASS=licm_global_load`. The dominance-based LICM refuses this loop
correctly; with the global-load pass off, the read stays in the loop.

## Reproducer

Program: `out/vla30_ag_glh.c` in the review directory (judge: hit). The non-`__TINYC__` arm of `BACK` is only so the hosts
compile; the judge's tcc is the ARM one. `lt` is `noinline` so clang does not fold the asm operand.

```c
#include <stdio.h>
static int G;
static int c;
#define NI __attribute__((noinline))
NI int lt(int a, int b) { return a < b; }
#ifdef __TINYC__
#define BACK(t) asm goto("cmp %0, #0\n\tbne %l1" ::"r"(t) : "cc" : L)
#else
#define BACK(t) asm goto("cmpl $0, %0\n\tjne %l[L]" : : "r"(t) : "cc" : L)
#endif
NI int f(int n) {
  int s = 0, k = 0;
L:
  s += G;
  k++;
  if (k < n && c) goto L;      /* the only backward JUMP: the detected loop is [L, this JUMPIF] */
  G = 1;                       /* in the loop through the asm goto, past end_idx */
  int r = lt(k, n);
  BACK(r);                     /* second latch, invisible to the entry scan */
  return s;
}
int main(void) { G = 2; c = 0; printf("%d\n", f(3)); return 0; }
```

Three iterations: the first adds 2, the store makes `G` 1, the next two add 1. Right answer 4.

| level | output |
|---|---|
| tcc -O0 and the judge's hosts (gcc, clang with ASan and UBSan) | `4` |
| tcc -O1, -O2, -Os | **`6`** (G read once as 2) |

Variants that hit as well (same directory, judge: hit):
- `out/vla30_ag_glh2.c`: with an extra `tbl[k] = 1` in the range, a write confined to another global. Want `7`, tcc `9`.
- `out/vla30_ag_cond1.c`: the read under `if (k & 1)`. Want `2`, tcc `4`.
- `out/vla30_ag_cond2.c`: both. Want `10`, tcc `12`.

Right with `TCC_DISABLE_PASS=licm_global_load` (the IR then keeps `V0 <-- V0 ADD G[DEREF]` inside the loop); wrong with
only `licm_global_load_post` off.

## Root cause

`source/opt/flat/loop/licm.c: tcc_ir_hoist_invariant_global_loads` — the entry scan (the `for (int j ...)` loop that sets
`bad`) and `glh_collect_global_writes` (the `idx > loop->end_idx` skip) share one unchecked assumption: that every
instruction of the loop and every edge into it is a `JUMP`/`JUMPIF` inside or outside that index range. The helpers of
this group answer for what they are asked and are not at fault: `loop_contains_vla` returned 0 (there is no VLA),
`glh_writes_sym` returned 0 because `glh_collect_global_writes` never showed it the store, `glh_shift_after` moved the
indices of later loops. Missing condition: **every back edge of the natural loop is a backward `JUMP`/`JUMPIF` at or before
`end_idx`, i.e. no `INLINE_ASM` with `IROP_A_MAY_BRANCH` outside `[start_idx, end_idx]` names a label inside it** (the
CFG that `licm_run` builds a moment later has these edges; the pattern loops do not).

`loop_contains_vla` has the same blind spot by construction (it scans `loop->body_instrs` only); no program was found for
which hoisting a load across a VLA allocation is wrong.

## Regression lock

None.

## Likely fix

In `tcc_ir_hoist_invariant_global_loads` (and `tcc_ir_hoist_invariant_field_ptr_loads`, which has the same scan), set
`bad = 1` for an `INLINE_ASM` outside the range whose label set names an instruction inside it; the cheapest sound form is
`bad = 1` for any `ir_op_has(jq->op, IROP_A_MAY_BRANCH)` in the function outside the range, as the scan already does for
`SWITCH_TABLE` and `IJUMP`.

**Fix complexity:** S
