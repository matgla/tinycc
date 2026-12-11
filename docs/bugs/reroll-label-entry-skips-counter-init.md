# ssa:reroll: a `goto *p` / `asm goto` entry at the start of a re-rolled run skips the counter init

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `reroll_rewrite`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)


## Summary

`reroll_rewrite` inserts `counter = 0` ahead of the run and moves jump and switch-table targets back onto it, but not
label records. A label on the run's first statement stays on the first body instruction, so `goto *p` or `asm goto`
to it enters the loop with the counter uninitialised.

## Reproducer

`out/cg.c` (-O2):

```c
#include <stdio.h>
unsigned g;
#define R g += x; g *= x; g ^= x;
__attribute__((noinline)) unsigned f(unsigned x, unsigned s, int sel)
{
  g = s;
  void *t[2] = { &&a, &&b };
  goto *t[sel];
a:
  g += 100;
b:
  R R R R R R
  return g;
}
int main(void)
{
  printf("%u\n", f(5, 1, 0));
  printf("%u\n", f(5, 1, 1));
  return 0;
}
```

| level | output |
|---|---|
| hosts, -O0, -O1 | `1689297`, `107565` |
| -O2, -Os | `1689297`, `21507` |

Same fault, with no output at -O2/-Os: `out/ag.c` (`asm goto`), `out/lab_after.c` (`&&a` where `a:` starts the run,
reached on the first call), `out/mid.c`, `out/after.c` (judge: hit, no output at -O2/-Os). With `TCC_DISABLE_PASS=ssa:reroll`, -O2 prints the right output for `cg.c`, `ag.c`,
`lab_after.c`, `mid.c` and `after.c` (checked at verification; without it all but `cg.c` time out at -O2).

IR after ssa:reroll (`cg.c`): `0006: V0 <-- #0`, body from `0007`, back-edge `JMP to 7`; label `b` is still anchored
on `0007`.

## Root cause

Pass: `ssa:reroll` (`source/ir/regalloc_entry.c:2632`).

`source/opt/flat/loop/reroll.c:reroll_rewrite` (lines 475-496) retargets JUMP/JUMPIF and switch tables by hand and
leaves `ir->label_pos` anchored on the old first instruction.

Missing condition: every entry into the run, labels included, must pass through the counter init.

## Regression lock

none

## Likely fix

Replace the hand-written retargeting (lines 477-496) with `tcc_ir_keep_label_ahead(ir, base)` (`source/ir/frame.c`),
which moves jumps, switch entries, labels and the jump-target mark. Call it before the back-edge is inserted.

**Fix complexity:** S
