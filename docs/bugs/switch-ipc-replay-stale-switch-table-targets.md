# Switch-IPC replay inserts instructions without moving switch-table targets

**Status:** open · **Severity:** correctness (miscompile, crash/hang) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)
**Fix complexity:** S

## Summary
When `tcc_ir_opt_switch_call_replace` replays a callee's global store into a caller that has a jump-table switch,
the table's targets are not shifted. Case entries then point one or more instructions early (here at the
SWITCH_TABLE itself).

## Reproducer
`out/jtmin.c` (also `out/jt.c`):

```c
#include <stdio.h>
int g;
__attribute__((noinline)) int f(int x) { g = x; return x + 1; }
__attribute__((noinline)) int c(int k)
{
  int r = f(5);
  switch (k) {
  case 0: r += 3; r ^= g; break;
  case 1: r += 11; r *= g; break;
  case 2: r -= g * 7; break;
  case 3: r += 77 + g; break;
  case 4: r *= g + 1; break;
  case 5: r += g * 3; break;
  case 6: r ^= 0x55 + g; break;
  case 7: r += k * g; break;
  }
  return r;
}
int main(void)
{
  for (int k = 0; k < 9; k++) { int r = c(k); printf("%d %d\n", r, g); }
  return 0;
}
```

hosts and -O0: `12 5, 85 5, -29 5, 88 5, 36 5, 21 5, 92 5, 41 5, 6 5` (one pair per line).
-O1: same as the hosts. -O2 and -Os: no output (the judge gets none; under `tcc_run` the program hangs until the
timeout, exit 124). With `TCC_DISABLE_PASS=ssa:switch_call_replace` -O2 is right (QEMU, verified).
With `TCC_DISABLE_PASS=ssa:switch_call_replace` the judge reports no difference.

## Root cause
Pass: ssa:switch_call_replace. `ssa:switch_call_replace`; `source/opt/flat/scalar/const_call_fold.c: switch_insert_before` (lines 871-888,
reached from `tcc_ir_opt_switch_call_replace:1169`) renumbers only JUMP/JUMPIF, labels and frame scopes.
`ir->switch_tables[].targets` and `default_target` keep the old indices.

Missing condition: every instruction index held anywhere, switch tables included, moves with an inserted instruction.

## Regression lock
none

## Likely fix
In `switch_insert_before`, add 1 to every `targets[j]` and `default_target` that is `>= before_idx`.
