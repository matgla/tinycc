# Switch-IPC replayed instructions carry orig_index 0 and break label addresses

**Status:** open · **Severity:** correctness (miscompile, crash) · **Found:** 2026-12-07 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)
**Fix complexity:** S

## Summary
A call replaced right after an address-taken label leaves the replayed store as the label's first instruction.
That instruction has `orig_index` 0, the same as the function's first one, so `&&label` resolves to a wrong address.

## Reproducer
`out/lab_after.c`:

```c
#include <stdio.h>
int g;
__attribute__((noinline)) int f(int x) { g = x; return x + 1; }
__attribute__((noinline)) int c(int k)
{
  static void *const t[] = { &&a, &&b };
  int r = k + 6; g = 5;
  goto *t[k];
a:
  r += f(7);
  return r + g;
b:
  r += f(9);
  return r * g;
}
int main(void) { for (int k = 0; k < 2; k++) { int r = c(k); printf("%d %d\n", r, g); } return 0; }
```

hosts and -O0: `21 7` / `153 9`. -O1: same as the hosts. -O2 and -Os: no output (the judge gets none; under `tcc_run` the program hangs until the
timeout, exit 124). With `TCC_DISABLE_PASS=ssa:switch_call_replace` -O2 is right (QEMU, verified).
In the -O2 object, symbols `a` and `b` are both at 0x1f (`c` starts at 0xc), in the middle of `c`'s entry code. out/lab.c
(the replayed call before the `goto *`, hosts `21 7` / `144 9`) also gives no output at -O2/-Os.

## Root cause
Pass: ssa:switch_call_replace. `ssa:switch_call_replace`; `const_call_fold.c: emit_replay_op` (line 939, `IRQuadCompact nq = {0}`),
called from `tcc_ir_opt_switch_call_replace:1169`. Once the NOPed FUNCPARAMVAL is compacted away,
`ir/frame.c` re-anchors the label on the next instruction's `orig_index` (frame.c:432), and `label_resolve`
returns the first instruction with that number. (Mechanism read from the code: `frame.c:label_resolve` (327-336) returns the first instruction whose orig_index equals
the label's anchor, so an anchor of 0 resolves to the function entry; the wrong symbols are observed.)

Missing condition: an inserted instruction has an `orig_index` no other instruction has (it also keys the
`barrel_shifts` and other side tables).

## Regression lock
none

## Likely fix
Give `nq` a fresh `orig_index`, as other inserting passes do, with side tables treating it as unannotated.
