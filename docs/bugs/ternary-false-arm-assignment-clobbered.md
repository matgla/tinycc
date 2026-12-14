# `c ? x : (b = v)` writes x into b when c is true

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review probes) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

When the false arm of `?:` is an assignment to a local, the true arm's value is also stored into that local.
Wrong already at -O0.

## Reproducer

`out/h.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int t(int c, int x, int y)
{
  int b = y;
  int r = c ? x : (b = 50);
  return r * 100 + b;
}
int main(void)
{
  int r = t(1, 3, 4);
  printf("%d\n", r);
  r = t(0, 3, 4);
  printf("%d\n", r);
  return 0;
}
```

| build | output |
|---|---|
| clang, gcc | 304, 5050 |
| tcc -O0 | **303**, 5050 |
| tcc -O1, -O2, -Os | **303**, 5050 |

IR (-O1, -O2, -Os), `b` is V0:

```
0002: JMP to 4  if "=="
0003: JMP to 6
0004: V0 <-- #50 [ASSIGN]     false arm
0005: JMP to 7
0006: V0 <-- P1 [LOAD]        true arm: x written into b
0007: V1 <-- V0 [ASSIGN]
```

Also `out/f.c`: `int r = y && x ? a-- : (b = a + 1);`, and `out/e.c`, `out/d.c` (nested `?:` with `(b = a + 1)` as the outer false arm); all judged o0.

## Root cause

Pass: none (front end). `source/frontend/gen/expr/cond.c:expr_cond_ternary`. `false_vreg = vtop->vr` (line 330) after `r2 = gv(rc)` is used as the
merge destination of both arms. The value of an assignment expression is the variable's own vreg, and `gv` does not
copy it, so the `ASSIGN true_vreg -> false_vreg` on the true path overwrites the variable. The validity test (lines 375-377, ASSIGN at 385) accepts
any vreg of type 1..3, named variables included.

Missing condition: the merge vreg is a temporary that no source variable names.

Not a fault of an optimizer pass.

## Regression lock

None.

## Likely fix

If `false_vreg` is not a TEMP, copy the false arm's value into a fresh temporary before `gjmp` and use that as the
merge vreg (64-bit, float and complex types included).

**Fix complexity:** S
