# `ssa:decrement_to_zero` rewrites a loop whose counter init a `goto` into the loop skips: the loop runs `limit` times instead of `limit - i0`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `dtz_try_region`) · **Reported by:** GLM-5.4

## Summary

`dtz_try_region` turns `V = 0; while (V < L) { body; ++V; }` into `V = L; do { body; --V; } while (V != 0)` and
NOPs the pre-test guard ("always passes since limit > 0", line 266). That is only true when the init `V = #0`
runs on every way into the loop. The pass finds the init by position only (`ASSIGN V, #0` up to 5 instructions
before the preheader, lines 95-109); nothing checks that control cannot reach the header test past it. A label on
the loop's guard reached by a plain `goto` skips both the init and (after the rewrite) the guard, and the loop
counts down from whatever value `V` has: `L - V0` trips become `V0` trips. The counter needs no other use, so the
trip count itself (body side effects) is wrong.

Known-bug check: `docs/bugs/README.md` lists the same class only for `loop_unroll`'s `find_induction_vars_ex`
(`iv-init-ignores-switch-and-asm-goto-entry.md`, computed goto / `asm goto`). This one is a plain `goto`, another
pass, another function.

## Reproducer

`d1.c` (`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right):

```c
#include <stdio.h>
volatile int g;
__attribute__((noinline)) int h(int x) { return x + 1; }
__attribute__((noinline)) int f(int c) {
  int i = 7, s = 0;
  if (c) goto L;
  i = 0;
L:
  for (; i < 10; ++i) { s += h(0); g++; }
  return s;
}
int main(void) { printf("%d\n", f(1)); return 0; }
```

| level | output |
| --- | --- |
| clang -O2 (ASan+UBSan), clang -O2, gcc -O2 | `3` |
| tcc -O0 | `3` |
| tcc -O1 | `7` |
| tcc -O2 | `7` |
| tcc -Os | `7` |

`f(1)`: `i` is 7 at the loop, 3 trips. After the rewrite `i = 10` (skipped by the `goto`, so still 7), the guard
`i < 10` is gone, the latch is `i != 0`: 7 trips.

`c2.c` is the same defect in a `do { ... } while` shape (`goto` onto the loop with `i = 7`, limit 10): hosts
`303`, tcc -O1/-O2/-Os `707`.

Pass: `ssa:decrement_to_zero`; function `dtz_try_region`, `source/opt/ssa/loop/decrement_to_zero.c` (near-identical
copy in `source/opt/flat/loop/decrement_to_zero.c`), lines 95-109 (init search) and 266-268 (guard NOP).

IR after `ssa:loop_header_dup` and after `ssa:decrement_to_zero` (`d1.c`, `f`):

```
0000: V0 <-- #7 [ASSIGN]        0000: V0 <-- #7 [ASSIGN]
0001: V1 <-- #0 [ASSIGN]        0001: V1 <-- #0 [ASSIGN]
0002: TEST_ZERO P0              0002: TEST_ZERO P0
0003: JMP to 6  if "!="         0003: JMP to 6  if "!="
0004: NOP                       0004: NOP
0005: V0 <-- #0 [ASSIGN]        0005: V0 <-- #10 [ASSIGN]     <- only the skipped init changed
0006: CMP V0,#10                0006: NOP                     <- guard removed
0007: JMP to 18  if ">=S"       0007: NOP
0008: PARAM0[call_0] #0         0008: PARAM0[call_0] #0
   ...                             ...
0014: V0 <-- V0 ADD #1          0014: V0 <-- V0 SUB #1
0015: CMP V0,#10                0015: CMP V0,#0
0016: JMP to 8  if "<S"         0016: JMP to 8  if "!="
```

## Root cause

`dtz_try_region`: the init is accepted by index distance only. There is no check that the init dominates the
header (every predecessor of the header block other than the latch passes through `init_idx`), nor that no
jump target lies between `init_idx` and `header_idx`.

## Regression lock

None.

**Missing condition:** the instruction `V = #0` must be executed on every path that reaches the loop's header test
(the init must dominate the header; no label between the init and the header may be a jump target of an edge that
does not come through the init).

## Likely fix

In `dtz_try_region`, after finding `init_idx`: reject when any instruction in `[init_idx + 1, header_idx]` is a
jump target (`is_jump_target`) whose source lies outside `[init_idx, header_idx]`, or more robustly with the CFG
the caller has (`dtz_try_candidate` passes only `sp`): reject unless every predecessor of the header block other
than the latch block lies in a block that is dominated by the block holding `init_idx`. Simpler: require that no
instruction between `preheader_idx` and `header_idx` (the preheader and guard) is a jump target except from the
fall-through.

**Fix complexity:** S
