# The partial unroller reads a loop's bound once, although the loop writes the bound's home slot through a pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `pu_rewrite`) · **Reported by:** MiniMax-M4

## Summary

`pu_invariant` accepts a bound that is "a register value not written in the loop", where "written" means an instruction
whose destination defines the bound's vreg.  A parameter whose address is taken is read through its home slot, and a
store through a pointer to it is not a definition of the vreg: the original loop re-reads the new value on every trip,
the preheader of the unrolled loop reads it once (`D = n - E`, `lim = iv + (D & -span)`) and the unrolled loop's test
never looks at it again.  The loop runs too many trips.

## Reproducer

`out/m2_alias_bound.c` in the review directory (`#pragma comment(option, "-funroll-loops")`, ARM Cortex-M33, QEMU):

```c
__attribute__((noinline)) int f(int n)
{
  int s = 0, *p = &n;
  for (int i = 0; i < n; i++) { *p = i; s += 1; }
  return s;
}
```

`f(5)` runs one trip (`*p = 0` makes the bound 0, `1 < 0` fails); `f(9)` likewise.  With the pass the preheader takes
`D = 5 - 0`, the unrolled loop runs four trips and the remainder leaves at `4 < 3`.

    want (hosts, tcc -O0, -O1, -Os):  1
1
0
1

    tcc -O2:                          4
1
0
8


The IR before the pass (`TCC_UNROLL_TRACE=1`, `out/m2.dump`) shows the loop as

    0003: CMP V2,P0          0007: T1***DEREF*** <-- T2 [STORE]      (T1 = &P0)
    0004: JMP to 14 if ">=S" 0008: V0 <-- V0 ADD #1

and the preheader the pass inserts as `0005: T10 <-- P0 SUB V2`, `0008: T11 <-- T10 AND #-2`,
`0009: T12 <-- V2 ADD T11`, with the copies' stores in between and no read of `P0` until the remainder.

## Root cause

`source/opt/ssa/loop/loop_unroll_partial.c`: `pu_invariant` (324) — the test at 331-332 counts only
`pu_defs_in(ir, vr, L->start, L->end)`, vreg definitions; a `STORE` through a pointer to the bound's slot is not one.
`pu_biv_var_ok` (189-200) already refuses a counter whose address is taken, for the same reason ("Read through a
pointer, the copies would see the BIV's value before the one add"); the bound has no such check.  `pu_rewrite`
consumes `L->n` once, at 965-984.

**Missing condition:** the bound the preheader reads once must not be written inside the loop by any instruction, not
only by one whose destination defines its vreg.

## Regression lock

none

## Likely fix

In `pu_invariant`, reject a register bound whose address is taken
(`ir_opt_vreg_address_taken_between(ir, vr, L->start, L->end)`, as `pu_biv_var_ok` does for the counters), or one that
a `STORE` in the loop may reach.  A local bound written through a pointer is already refused earlier (`skip: shape`),
so the parameter case is what the check has to catch.

**Fix complexity:** S
