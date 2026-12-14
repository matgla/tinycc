# ssa:memmove_global_fwd deletes a struct copy that a loop reads again through the slot, before the copy

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_memmove_global_load_fwd` turns `y = global; ... y.f` into reads of the global and NOPs the copy.
It scans for uses of `y` only after the copy (`k > ci`). In a loop a read of `y` that comes before the copy in program
order sees the previous iteration's copy. The copy is gone, so that read sees the slot's initial contents.

## Reproducer
`out/b1.c` (y read before the copy, in the loop; no initial value needed):
```c
struct S { int a, b, c, d, e, f, g, h, i, j; };
struct S g = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
__attribute__((noinline)) int f(int n, int m) {
  struct S y; int r = 0;
  for (int i = 0; i < n; i++) { if (i) r += y.a * 10; y = g; r += y.b; g.a += m; }
  return r;
}
/* f(4,1) */
```
Output: hosts and tcc -O0 `68`; tcc -O1, -O2, -Os `8`. With `TCC_DISABLE_PASS=ssa:memmove_global_fwd` correct.
Also `out/b2.c` (same loop, the earlier read is `p->a` through a pointer `p = &y` set before the loop: 114 vs 408)
and `out/b4.c` (`r += y.c` before a conditional copy `y = g` in the loop: 22 vs 30).

## Root cause
source/opt/flat/memory/struct_copy_roundtrip_elim.c: tcc_ir_opt_memmove_global_load_fwd, the use scans at lines 661
(worklist scan, `k = ci + 1`) and 778 (direct StackLoc scan, `k = ci + 1`), and the rewrite at 903-904 which NOPs the copy.
Missing condition: every use of the slot, and of any address derived from it, must lie after the copy and not be reachable
from the end of the function back to before it (no reference to D at an index below ci, and no back edge to before ci
that lets a later read reach an earlier one).

## Likely fix
Also scan k < ci for references to D (direct StackLoc in range, and uses of the seeded vregs) and refuse if any exists;
or refuse when a back edge covers ci. The first is enough because the loads that are rewritten are all after ci.

**Fix complexity:** S
