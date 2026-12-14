# ssa:sccp: a slot written in the 129th loop of a function keeps its first value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (second reading of the card of `tcc_ir_detect_loops`) · **Reported by:** claude-opus-5-5

## Summary

`tcc_ir_detect_loops` stops at `LICM_MAX_LOOPS` (128) back edges. `ssa:sccp` takes "in no reported loop" as a proof that no
later trip writes the slot. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
volatile int g;
#define W4 while (g); while (g); while (g); while (g);
#define W16 W4 W4 W4 W4
#define W64 W16 W16 W16 W16
__attribute__((noinline)) int f(int n, int k)
{
  int a[4], s = 0;
  a[0] = 5; a[1] = 1; a[2] = 2; a[3] = 3;
  W64 W64
  for (int i = 0; i < n; i++) {
    if (a[0] == 5) s += 1; else s += 100;
    a[0] = 7;
  }
  return s + a[k & 3];
}
int main(void) { printf("%d\n", f(3, 1)); return 0; }
```

202 at -O0 and in clang, **4** at -O1, -O2 and -Os. With 127 such `while` loops before it the result is right, with 128 it is
wrong. Right with `TCC_DISABLE_PASS=ssa:sccp`. `TCC_IR_EXEC=200` names the pass: `after ssa:sccp: returns 0x4, was 0xca`.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with `-fsanitize=undefined,address` is silent.

## Root cause

`source/opt/flat/loop/loop_detect.c:146`: the cap is a `break`, and the caller cannot see that the list is cut.
`source/opt/ssa/scalar/sccp.c`, `sccp_loop_clobbers_slot`: `if (span_lo < 0) return 0;` (the load is in no loop) means "not
clobbered". The dominator walk of `sccp_resolve_stack_load_raw` then finds the store in the entry block, and the alias scan
covers only the instructions between that store and the load, not the store after the load in the same body.
`sccp_loop_writes_slot_between` reads the same list.

The missing condition: **every cycle through the load is covered by a reported loop**.

## Regression lock

None.

## Likely fix

Answer the question from the CFG: is there a path from the load back to itself through a write of the slot? That also closes
[the computed goto case](sccp-computed-goto-back-edge.md). Smaller: an `incomplete` flag in `IRLoops`, set at the cap, and sccp
answers BOTTOM when it is set. Raising the cap only moves the limit.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: Either an incomplete flag on IRLoops set at the LICM_MAX_LOOPS break in loop_detect.c and read by sccp_loop_clobbers_slot in sccp.c, or a CFG path test in that same function.)
