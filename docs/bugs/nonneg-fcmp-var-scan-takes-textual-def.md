# ssa_vreg_is_nonneg takes the textually nearest slot def of a VAR: a call through its address, a jump or a back edge is ignored

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (group review of `source/opt/ssa/cfg/branch.c`, programs by GLM-5.4; judged and attributed by claude-opus-5-5) · **Reported by:** GLM-5.4, claude-opus-5-5

## Summary

`d = fabs(x); ...; d < 0.0` folds to false when `d` is an unpromoted VAR (its address is taken) and the value read at the
compare is not that `fabs`: a call writes `d` through the pointer, a jump skips the `fabs`, or the loop's back edge brings
in a later definition. -O1, -O2 and -Os; -O0 is right.

## Reproducer

Plain C, `-O1` (also `-O2`, `-Os`). Hosts and tcc -O0: `0 1`. tcc -O1/-O2/-Os: `0 0`.

A call writes the slot through its address:

```c
#include <stdio.h>
#include <math.h>
double *gp;
__attribute__((noinline)) void w(void) { *gp = -1.0; }
__attribute__((noinline)) int f(double x, int k) {
  double d;
  gp = &d;
  d = fabs(x);
  if (k) w();
  return d < 0.0;
}
int main(void) { printf("%d %d\n", f(2.0, 0), f(2.0, 1)); return 0; }
```

A jump enters between the textual def and the compare (`f(-3.0, 0)`, `f(-3.0, 1)`):

```c
__attribute__((noinline)) int f(double x, int k) {
  double d;
  gp = &d;
  d = x;
  if (k) goto L;
  d = fabs(x);
L:
  return d < 0.0;
}
```

A loop-carried value whose def lies textually after the read (`f(2.0, -3.0, 1)`, `f(2.0, -3.0, 0)`):

```c
__attribute__((noinline)) int f(double a, double b, int k) {
  double d;
  gp = &d;
  d = fabs(a);
  for (;;) {
    if (k) return d < 0.0;
    d = b;
    k = 1;
  }
}
```

The non-negative def need not be `fabs`: a conversion from unsigned does the same (program by MiniMax-M4, same group, also
`float`):

```c
__attribute__((noinline)) void setneg(float *p) { *p = -5.0f; }
__attribute__((noinline)) int f(unsigned u) { float v = (float)u; setneg(&v); return v < 0.0f; }
```

`f(3u)`: hosts `1`, tcc -O1/-O2/-Os `0`.

## Root cause

`source/opt/ssa/cfg/branch.c`, `ssa_vreg_is_nonneg` (1279), VAR branch (1291-1312): the scan walks back from `use_idx`
in instruction order and takes the first slot def it meets as the value read. It returns 0 on a store it cannot place,
but it:

- does not stop at a call (`FUNCCALL*` has no VAR dest and is not a STORE), although `d`'s address has escaped;
- does not stop at a jump target, so the nearest def above is not the reaching def when another path enters below it;
- does not stop at the block start, so a def on the back edge (textually after the read) is never seen.

Missing conditions: **the def found reaches the use on every path, and nothing between them can write the slot** (no call
or other escape write while the address is taken).

Both users are affected: `ssa_fold_nonneg_fcmp` (1436, the reproducers above) and `ssa_fold_nonneg_cmp` (1388, the
libcall compare).

## Regression lock

None.

## Likely fix

Not tried. Stop the VAR scan with "unknown" at a jump target (`is_jump_target`), at a jump/branch, and at any call; or keep
it to the use's basic block and give up at its start. A def in the same block with no call or escape write between it and
the use is then the reaching one.

**Fix complexity:** S
