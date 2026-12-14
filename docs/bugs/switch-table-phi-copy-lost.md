# Phi copies for a SWITCH_TABLE edge are placed before the dispatch and overwrite a value other cases still read

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ra_collect_phi_copies_for_pred`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a block ending in SWITCH_TABLE, `ra_resolve_phis` asks for the copies of all successors at once
(`succ_filter == -1`) and puts them before the dispatch.  When one case target is a loop header that dominates the
switch, its phi destination is still live on the other case edges, and the back-edge copy destroys it (lost copy).

## Reproducer
`out/g.c`, judge verdict `hit` (irexec names `ra_resolve_phis`).

| | output (one number per line) |
|---|---|
| hosts, tcc -O0 | `301 102 3 -2` |
| tcc -O1, -O2, -Os | `401 202 103 -2` |

```c
#include <stdio.h>
__attribute__((noinline)) int f(const unsigned char *sel)
{
  int old, i = 0;
  goto H;
D:
  switch (sel[old]) {
  case 0:
  H:
    old = i;
    i = i + 1;
    goto D;
  case 1: return old * 100 + 1;
  case 2: return old * 100 + 2;
  case 3: return old * 100 + 3;
  case 4: return old * 100 + 4;
  case 5: return old * 100 + 5;
  }
  return -old;
}
int main(void)
{
  unsigned char a[] = {0, 0, 0, 1}, b[] = {0, 2}, c[] = {3}, d[] = {0, 0, 9};
  printf("%d\n", f(a));
  printf("%d\n", f(b));
  printf("%d\n", f(c));
  printf("%d\n", f(d));
  return 0;
}
```

IR at -O1 (`-dump-ir-passes=all`). Before: block B2 is `0006: SWITCH_TABLE T11`, B3 (case 0) has
`T13 <-- PHI [B0: T14, B2: T16]`, B4..B8 (cases 1..5) read `T13`. After `ra_resolve_phis`:

```
0007: T13 <-- T16 [ASSIGN]          the B2->B3 phi copy, placed before the dispatch
0008: VReg? <-- T11 SWITCH_TABLE #0
0013: T2 <-- T13 MLA #100 + #1      case 1 reads T13: already old + 1
SWTAB 0: min=0 max=5 default=27 targets=[9,12,15,18,21,24]
```

## Root cause
Pass: none (mandatory phi resolution before register allocation; no `TCC_DISABLE_PASS` name).
`source/ir/regalloc_phi.c`: `ra_resolve_phis` (642). In its per-block loop, a JUMPIF terminator gets edge-specific
copies (784-866: target copies behind an inverted branch, fall-through copies after it); every other terminator,
SWITCH_TABLE included (780), gets all successors' copies at once through
`ra_collect_phi_copies_for_pred(ir, cfg, ssa, b, -1, ...)` (879), inserted before the terminator. SWITCH_TABLE's
critical edges are not split.

Missing condition: copies for one successor of a multi-way terminator may run before it only if their destinations are
dead on every other successor edge and are not read by the terminator.

## Regression lock
None.

## Likely fix
For SWITCH_TABLE, collect per successor and emit each non-empty set in a stub (copies + JUMP to the old target),
retargeting that table's entries (and default) to the stub.

**Fix complexity:** M
