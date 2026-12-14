# `fold_double_neg` forwards `-b` over a new assignment to the parameter `b`: `b = q; -(-b)` reads the new `b`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (review of `fold_double_neg`) · **Reported by:** GLM-5.4

## Summary

`fold_double_neg` rewrites `#0 SUB (#0 SUB z)` into `ASSIGN z` for any non-lval VREG `z`. A PARAM vreg
is such an operand, and a parameter can be assigned again between the two SUBs (a `STORE P0` that does
not touch the single-def TEMP the pair is built on). The rewrite then reads the new value of `b` where
the program negates the old one. `fold_xor_cancel_src1/src2` have the guard this fold lacks
(`is_imm32(kept) || fold_single_def_temp(ctx, kept)`).

## Reproducer

`out/dn_param.c`, wrong at -O1, -O2 and -Os; tcc -O0 and the hosts print `-1`.

```c
#include <stdio.h>
volatile int vq = 9, vb = 4;
__attribute__((noinline)) int g(int b, int q) {
  int t = -b;        /* t = -4 */
  b = q;             /* b = 9 */
  int r = -t;        /* r = 4, was compiled as b = 9 */
  return r - b - t;  /* 4 - 9 + 4 = -1, tcc -O1+ prints 9 */
}
int main() { printf("%d\n", g(vb, vq)); return 0; }
```

IR of `g` (`-dump-ir-passes=all`), `ssa:fold` is where it goes wrong:

```
after ssa:cprop                             after ssa:fold
0000: T3 <-- #0 SUB P0                      0000: T3 <-- #0 SUB P0
0002: P0 <-- P1 [STORE]                     0002: P0 <-- P1 [STORE]
0003: T4 <-- #0 SUB T3                      0003: T4 <-- P0 [ASSIGN]      <- reads the new P0
0004: T1 <-- T4 SUB P0                      0004: T1 <-- T4 SUB P0
0005: T2 <-- T1 SUB T3                      0005: T2 <-- T1 SUB T3
```

The judge: `hit dn_param.c {"want": "-1\n", "got": {"O1": "9\n", "O2": "9\n", "Os": "9\n"}, "irexec": "ssa:fold"}`.
The same shape with a local variable instead of a parameter (`out/dn_var.c`, function `f`) is compiled
correctly: the local is read as an lval and the guard rejects it.

## Root cause

`source/opt/ssa/scalar/fold.c`: `fold_double_neg`, lines 892 and 894-897. The guard accepts
`psrc2.tag == IROP_TAG_VREG && !psrc2.is_lval` without asking whether that vreg still holds the same
value at instruction `i`.

Missing condition: `psrc2` must hold the same value at `pidx` and at `i` — an immediate or a single-def
TEMP (as `fold_xor_cancel_*` require) — not a PARAM/VAR vreg that an instruction between the two SUBs
redefines.

## Regression lock

none yet.

## Likely fix

In the guard of `fold_double_neg` replace line 892 by
`is_imm32(psrc2) || (psrc2.tag == IROP_TAG_VREG && !psrc2.is_lval && fold_single_def_temp(ctx, psrc2))`,
and keep the width test against the kept operand. `fold_bitcomp_src2` (same block, `src1` any non-lval
vreg) has the same shape and should get the same treatment.

**Fix complexity:** S
