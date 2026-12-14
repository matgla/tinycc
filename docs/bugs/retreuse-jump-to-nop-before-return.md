# ssa:branch return_const_reuse returns V for a constant although a jump enters through a NOP slot right before the return

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review of `ssa_fold_return_const_reuse`) · **Reported by:** claude-sonnet-5-5

## Summary
`ssa_fold_return_const_reuse` (`source/opt/ssa/cfg/branch.c`, gen `branch_retreuse` of pass `ssa:branch`, -O2/-Os only) turns
`RETURNVALUE #C` into `RETURNVALUE V` when the return is entered only through the `==` edge of `CMP V,#C` / `TEST_ZERO V`.
It counts the predecessors by looking for jumps whose target is exactly `ret_idx` (lines 1534-1565), and it proves "no
fall-through" by skipping NOPs backwards to an unconditional diversion (lines 1520-1529).  A NOP slot between that diversion and
the return can be a jump target: an earlier SSA pass NOPs the instruction a label sits on and leaves the jump pointing at the
slot.  That jump targets `ret_idx - k`, not `ret_idx`, so it is not counted, and it falls through the NOPs into the return on a
path where V is not C.  The return then gives V instead of C.

## Reproducer
`out/b2.c` (judged "hit"; `out/b1.c` is the same with three calls):
```c
#include <stdio.h>
__attribute__((noinline)) int g(int x, int c, int a)
{
  int t;
  if (x == 5) goto L;
  if (c) goto M;
  return a;
M:
  t = a * 3 + c;
  (void)t;
L:
  return 5;
}
int main(void)
{
  printf("%d\n", g(4, 1, 2));
  return 0;
}
```
| level | output |
|---|---|
| clang ASan+UBSan, clang -O2, gcc -O2, tcc -O0, tcc -O1 | `5` |
| tcc -O2, -Os | `4` (the value of `x`) |

`TCC_DISABLE_PASS=ssa:branch` does not help: `ssa:guard_collapse` calls `ssa_opt_branch` itself (judge then names `ssa:guard_collapse`).
The gen has no switch of its own (`branch_gens` is a hand-written table).

IR (`-dump-ir-passes=all`, -O2), before `ssa:branch` and after it:
```
0000: CMP P0,#5                          0000: CMP P0,#5
0001: JMP to 8  if "=="                  0001: JMP to 8  if "=="
0002: TEST_ZERO P1                       0002: TEST_ZERO P1
0003: JMP to 6  if "!="  -> NOP slot 6   0003: JMP to 6  if "!="
0004: NOP                                0004: NOP
0005: RETURNVALUE P2                     0005: RETURNVALUE P2
0006: NOP   <- label M, jumped to        0006: NOP
0007: NOP                                0007: NOP
0008: RETURNVALUE #5                     0008: RETURNVALUE P0      <- wrong on the path 0003 -> 0006 -> 0008
```

## Root cause
- pass: `ssa:branch`, gen `branch_retreuse`
- function: `ssa_fold_return_const_reuse`, `source/opt/ssa/cfg/branch.c`
- lines: 1520-1529 (NOP skip) with 1534-1565 (only `target == ret_idx` is a predecessor)

Missing condition: no jump may target an instruction in `(p, ret_idx]`, p being the diversion found at line 1520; only a jump to
`ret_idx` itself is looked for.

## Regression lock
None.

## Likely fix
Count a jump as a predecessor when its target `t` satisfies `p < t && t <= ret_idx` (the same range for JUMP, JUMPIF and the
switch-table entries), or stop the NOP skip at line 1521 when `is_jump_target` is set on the NOP.  With a range test the `JMP to 6`
above makes `npred` 2 (and `bad`), and the rewrite is refused.

**Fix complexity:** S
