# ssa:loop_unroll_midexit takes constants from above a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `mx_unroll`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`mx_entry_state` reads the constants known on entry to the loop from the straight-line code above it, and stops at the first
instruction with `is_jump_target`. The label of a computed goto (`&&L`, `goto *p`) is not a jump target in that sense: no JUMP
names it, the CFG learns it from `ir->label_pos`. A label between `i = 0;` and the loop is therefore passed, the counter is
taken as 0, and the loop is unrolled for 4 trips. The computed goto enters at the label with another counter value and needs more.
The copies end without a back edge: the loop stops too early.

Wrong code at -O2 and -Os. The program: `/home/mateusz/.cache/tinycc-review/son55/loop_unroll__mx_unroll/`h1.c`.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int gv;
NI int f(int c)
{
  int i, s = 0;
  void *t = &&L;
  if (c) { i = -3; goto *t; }
  i = 0;
L:
  gv = 7;
  for (;;) {
    s += 1;
    i++;
    if (i == 4) break;
    s ^= 2;
  }
  return s * 100 + gv;
}
int main(void)
{
  printf("%d %d\n", f(0), f(1));
  return 0;
}
```

| level | output |
|---|---|
| clang (ASan+UBSan, -O2), gcc -O2, tcc -O0, tcc -O1 | `607 1107` |
| tcc -O2, tcc -Os | **`607 407`** |

`f(1)` enters at `L` with `i = -3`: 7 trips, `s` = 11; the unrolled code has 4.

```
=== AFTER ssa:loop_unroll_midexit ===
0005: V0 <-- #0 [ASSIGN]
0006: GlobalSym(1589)***DEREF*** <-- #7 [STORE]       the label L (IJMP GlobalSym(1593) at 0004)
0007: V1 <-- V1 ADD #1 ... four copies, the last without a back edge
```

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `mx_entry_state` (687-735): the scan breaks on `q->is_jump_target` (lines 695, 713, 732) and on
branches and returns (700-702). A label of `ir->label_pos` has no `is_jump_target`; `IJUMP` is above or below the scan and
is not met. (Labels the loop itself contains are handled: `lcs_mark_headers` drops such loops. An `asm goto` target is a flagged
jump target, so that case is right: judged `same`.)

Missing condition: **no instruction between the constant's definition and the loop header is a label whose address is taken
(a place where another path can join)**.

## Regression lock

None.

## Likely fix

In `mx_entry_state` stop at an instruction index that is a `ir->label_pos[IR_LABEL_WORDS * k + 1]` entry when the function has an
`IJUMP` (as `tcc_ir_cfg_build` does at cfg.c:272-277), or set `is_jump_target` for those positions.

**Fix complexity:** S
