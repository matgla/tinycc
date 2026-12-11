# ssa:licm: the entry jump of an outer loop skips what was hoisted out of the inner one

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `licm_move_jump_target_off_nop`) · **Reported by:** claude-opus-5-5

## Summary

When everything in the header block of an outer loop is hoisted, the jumps to it are moved on to the next real instruction: the
header of the inner loop. The hoist of the inner loop, in the same run, still takes the empty block for its preheader and puts
its code there. The moved jumps skip it. Wrong code at -O1, -O2 and -Os, in an ordinary `for (;; i++)`.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) unsigned g(unsigned a, unsigned b, int n, int m, unsigned c)
{
  unsigned s = 0;
  int j = 10;
  for (int i = 3;; i++, m--) {
    unsigned t = a * b;
    do { unsigned u = i * c; s += u ^ t; s = s * 3 + u; } while (--j > m);
    s ^= t;
    if (i >= n) return s;
  }
}
int main(void) { printf("%u\n", g(3, 5, 5, 8, 11)); return 0; }
```

`6717` at -O0 and in clang; at -O1, -O2 and -Os something else (**`2415918581`** here): `u` is an uninitialised register in the first trip.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with `-fsanitize=undefined,address` is silent.
Right with `TCC_DISABLE_PASS=ssa:licm`; `TCC_IR_EXEC=200` names that pass.

## Root cause

```
before                              after ssa:licm
0004: JMP to 9                      0004: V3 <-- P0 MUL P1
0005: ... i++, m--                  0005: JMP to 13            skips 11
0009: V3 <-- P0 MUL P1   outer      0006: ... i++, m--
0010: V4 <-- V2 MUL T7   inner      0010: NOP
...                                 0011: V4 <-- V2 MUL T7     hoisted out of the inner loop
0018: JMP to 10  if ">S"            0012: NOP
                                    0013: T3 <-- V4 XOR V3
```

`source/opt/flat/loop/licm.c`, `licm_run` builds one CFG and only shifts its indices (`next_loop:`). `licm_move_jump_target_off_nop`
(583), called after each hoist (3066), changes edges: 4 -> block 9 becomes 4 -> block 10. The CFG still says that block 9 is the only
way into the inner loop. The insertion at the inner header's start then shifts every jump that names it, the entry jump included; the
guard at `insert_pos < cfg->blocks[h].start_idx` looks only at insertions before the header.

It takes an outer loop that is processed first, so one whose latch stands before its header. That is the frontend's layout of
`for (;; step)`: step, then body.

Missing condition: **the retargeted jump stays in the block it entered**, as long as that CFG is in use.

## Regression lock

None.

## Likely fix

Note the NOP positions, or just sweep all NOPs that are jump targets, and retarget once after the last loop of the run, when the CFG is
no longer used. Smaller, but it trusts the flag: return when the instruction at `t` is itself a jump target.

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: licm_run and licm_move_jump_target_off_nop in opt/flat/loop/licm.c: the CFG edges and NOP-jump-target bookkeeping must stay consistent across loops of one run, touching the hoist insertion logic and the retarget helper.)
