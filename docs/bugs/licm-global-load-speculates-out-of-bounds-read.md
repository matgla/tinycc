# licm_global_load executes a guarded out-of-bounds global read before the loop, and the program faults

**Status:** open · **Severity:** correctness (crash in a valid program) · **Found:** 2026-12-13 (Sonnet review of `tcc_ir_hoist_invariant_global_loads`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The pass moves every candidate read to the preheader, including a read that the loop reaches only under a condition. A
named global at offset 0 is always readable, but a constant addend outside the object is not: the guarded read is never
executed by the program and is executed by the compiled code.

## Reproducer

```c
#include <stdio.h>
int a[4] = {1, 2, 3, 4};
__attribute__((noinline)) int run(int n, int far)
{
  int s = 0;
  int i = 0;
  do {
    s += a[0];
    if (far)
      s += a[0x0c000000];
  } while (++i < n);
  return s;
}
int main(void)
{
  printf("%d\n", run(10, 0));
  return 0;
}
```

clang (ASan, UBSan), clang -O2, gcc -O2 and tcc -O0: `10`. tcc -O1, -O2, -Os: no output, HardFault with BFAR=0xB0000000, the address of
`a[0x0c000000]`. With `TCC_DISABLE_PASS=licm_global_load` all three print `10`; `licm_global_load_post`, `ssa:licm` or `ssa:load_cse`
off changes nothing.

```
0002: T2 <-- GlobalSym(a)***DEREF*** [LOAD]
0003: T3 <-- GlobalSym(a)+805306368***DEREF*** [LOAD]      before the loop and before the test of `far`
0005: TEST_ZERO P1
```

The large index makes the fault visible; any out-of-object constant offset is read speculatively.

## Root cause

Pass: `licm_global_load`. `source/opt/flat/loop/licm.c:tcc_ir_hoist_invariant_global_loads`, candidate collection (lines 465-486): neither the
addend against the symbol's size nor whether the read is executed on every iteration is tested.

Missing condition: **the hoisted read is inside its object (`addend + access size <= sizeof sym`), or the loop executes it on every entry**.

## Regression lock

none

## Likely fix

Skip a candidate whose `addend < 0` or `addend + size` exceeds the symbol's type size (unknown size: only addend 0).

**Fix complexity:** S
