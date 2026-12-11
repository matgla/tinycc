# guard_collapse's jump cleanup runs under a SWITCH_TABLE with live phis and breaks phi copy placement

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_ssa_opt_guard_collapse_ex`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The cleanup gate in `tcc_ir_ssa_opt_guard_collapse_ex` rejects JUMPIF and backward JUMP but not SWITCH_TABLE, which is
live branching with phi joins.  The cleanup runs before `ra_resolve_phis`.  A block whose instructions are all NOP'd
still owns a phi copy (placed at its end).  Retargeting moves `goto L` past that block, so the copy is skipped;
`eliminate_fallthrough` deletes the previous arm's `JUMP M`, so that arm falls into L's copy and is overwritten.

## Reproducer
-O1, -O2, -Os (-O0 and hosts agree):

```c
#include <stdio.h>
int g;
__attribute__((noinline)) int f(int k, int a, int b)
{
  int x = a * 11;
  int v = x;
  switch (k & 3) {
  case 0: goto A;
  case 1: goto B;
  case 2: goto C;
  case 3: goto D;
  }
  __builtin_unreachable();
A: g += 1; goto L;
B: g += 2; goto L;
C: v = b + 7; g ^= 5; goto M;
D: v = b & 6; g += 19; goto M;
L:
  { int d = a + 1; d = d * 3; }
M:
  return v;
}
int main(void)
{
  for (int k = 0; k < 4; k++) { int r = f(k, 100 + k, 20); printf("%d %d %d\n", k, r, g); }
  return 0;
}
```

| build | output (lines `k r g`) |
|---|---|
| hosts, tcc -O0 | `0 1100 1` / `1 1111 3` / `2 27 6` / `3 4 25` |
| tcc -O1, -O2, -Os | `0 0 1` / `1 1 3` / `2 27 6` / `3 1133 25` |

`TCC_DISABLE_PASS=ssa:guard_collapse` gives the right output at -O1 and -O2 (`tcc_run` on QEMU).  Also `out/i1.c`,
`out/i4.c` (an 8-way switch, the same shape): hit at -O1, -O2, -Os.

## Root cause
Pass: `ssa:guard_collapse`.
`source/opt/ssa/cfg/guard_collapse.c`, `tcc_ir_ssa_opt_guard_collapse_ex`, gate at lines 76-94; rewrites at 109-116.
IR of `min.c` at -O1 (`-dump-ir-passes=all`): before the pass, arms A/B end `JMP to 23` (L, all NOPs), C and D
`JMP to 25` (M); the phi is `T6 <-- PHI [B8: T9, B9: T10, B10: T8]` with B10 = the NOP block of L.  After the pass,
A/B jump to 26 (the RETURNVALUE) and D's `JMP to 25` is gone.  `ra_resolve_phis` then places the copies by the old
blocks: `T6 <-- T10` at the end of D, `T6 <-- T8` in L's slot after it, so A/B skip their copy (return a stale T6)
and D falls into `T6 <-- T8` (returns `a*11`).

Missing condition: the cleanup may run only when no live phi depends on the block layout, so a SWITCH_TABLE (any
branch besides a forward JUMP) must disqualify it as JUMPIF does.

## Regression lock
none

## Likely fix
At line 78 also disqualify `TCCIR_OP_SWITCH_TABLE` (and `IJUMP`, `INLINE_ASM`, as `ssa_opt_global_store_dse` does at
`source/opt/ssa/memory/global_store_dse.c:59`).

**Fix complexity:** S
