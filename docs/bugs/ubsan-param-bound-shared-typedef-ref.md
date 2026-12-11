# -fsanitize=bounds: array parameters of one typedef share a bound, so a[i] is checked against b's start

**Status:** open · **Severity:** correctness (false trap at every level, tcc -O0 included) · **Found:** 2026-12-09 (Sonnet review of `ubsan_param_subscript`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ubsan_param_subscript` (source/frontend/gen/op/ubsan.c) finds the recorded bound of an array parameter by
comparing `ubsan_param_bounds[i].ref == base->type.ref`, innermost first. Two parameters declared with the same
typedef'd array type have the same `type.ref` Sym, so a subscript of the first one finds the second one's entry and
tests `(a - b_start) + i < n`, which fails for distinct arrays: a valid program traps.

## Reproducer
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-fsanitize=undefined")
#endif
typedef int A4[4];
__attribute__((noinline)) int f(A4 a, A4 b, int i) { return a[i] * 10 + b[i]; }
int main(void)
{
  static int x[4] = {1, 2, 3, 4};
  static int y[4] = {5, 6, 7, 8};
  printf("%d\n", f(x, y, 1));
  printf("%d\n", f(y, x, 3));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `26` / `84` |
| tcc -O0, -O1, -O2, -Os | no output, rc 1 (HardFault, CFSR=0x00010000: the sanitizer's UDF trap) |

The judge's verdict is `o0` (out/p1.c); the other levels were run on QEMU (`tcc_run`). The same program with
`int a[4], int b[4]` instead of the typedef is `same` (out/p2.c). Two more -O0 runs pin the cause: `f(x, x, 1)`
(both parameters the same array, so `a - b_start == 0`) prints `22`; `f(A4 a, A4 b, int i) { return a[i] + (b != 0); }`
called as `f(x, y, 1)`, which subscripts only `a`, still traps.

## Root cause
Pass: none (front end, the -fsanitize=bounds check emitted while parsing).
- source/frontend/gen/op/ubsan.c:1226-1228: the bound is chosen by type Sym only; `pb->param_vr` (recorded in
  `ubsan_param_bound`, line 1142) is not compared.
- That parameters spelled `int a[4]` get a Sym each while a typedef's parameters share one is an inference from the
  p1/p2 contrast and the runs above, not traced in the declarator code.

Missing condition: the bound's parameter must be the one `base` was derived from, not merely have the same array type Sym.

## Regression lock
none

## Likely fix
Give each array parameter its own pointer type Sym when it is adjusted (so `ref` identifies the parameter), or record
and match the parameter identity (its Sym or vreg) in addition to `ref`, skipping the check when the base cannot be
tied to one parameter.

**Fix complexity:** S
