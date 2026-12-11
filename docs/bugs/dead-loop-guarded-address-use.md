# ssa:dead_loop keeps the value from before the loop when the variable is used as an address: `while (i < n) a = P + 1, i++; *a = 99;`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (second reading of the card of `rewrite_loop_exit_phis_guarded`) · **Reported by:** claude-opus-5-5

## Summary

The guarded arm replaces a loop by a SELECT and moves the uses of the phi to it, except uses as an address (`*a`). Those still name
the phi, which has just lost its latch operand and now is the value from before the loop. A store goes to the wrong address. The
constant must be an address written as a number, as for device registers. Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
#define P ((unsigned *)0x20001000)   /* unused RAM of the board */
__attribute__((noinline)) void wr(int n)
{
  unsigned *a = P;
  int i = 0;
  while (i < n) { a = P + 1; i = i + 1; }
  *a = 99;
}
int main(void)
{
  P[0] = P[1] = 0;
  wr(2);
  printf("%u %u\n", P[0], P[1]);       /* 0 99 */
  return 0;
}
```

`0 99` at -O0 and -O1; **`99 0`** at -O2 and -Os. Not a program for the host (fixed addresses).

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O2"`. Right with `TCC_DISABLE_PASS=ssa:dead_loop`; `TCC_IR_EXEC=200` names that pass.

## Root cause

`source/opt/ssa/loop/dead_loop.c`, `rewrite_loop_exit_phis_guarded`, 864-877. `wr` after the pass:

```
0003: T7 <-- #536875012 SELECT #536875008 [SELECT cond=0x9c]
0007: T0 <-- T7 [ASSIGN]
0008: T1***DEREF*** <-- #99 [STORE]        T1 is the phi, its loop edge is gone
```

`dl_subst_uses` (445) looks at src1 and src2 without `is_lval` only. Not at a dereferenced source, not at the destination of a
STORE, not at the accumulator of an MLA. When it reports no hit, the caller goes on (`u++`).

Missing condition: **after the rewrite no instruction outside the loop reads a candidate phi**. `rewrite_loop_exit_phis` has the same
gap without harm: `try_kill_loop_body` (629-632) asks again before it deletes the loop.

The load variant, `return *a;`, is wrong too and prints `536875008 536875008` instead of `7 8`: `ssa:sccp` then drops the dereference,
a defect of its own, [sccp-constant-address-loses-dereference.md](sccp-constant-address-loses-dereference.md).

## Regression lock

None.

## Likely fix

When candidates are collected, refuse a phi with a use that `dl_subst_uses` cannot rewrite. Or rewrite all operand positions,
keeping `is_lval`.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: rewrite_loop_exit_phis_guarded in opt/ssa/loop/dead_loop.c only needs to refuse a candidate phi that has a use dl_subst_uses cannot rewrite (lval dest, deref, MLA accumulator).)
