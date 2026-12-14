# A constant `_Complex double` division in a static initializer is "not constant"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `gen_opif`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`gen_opif` can fold a division of two complex constants, but for `_Complex double` it never sees two constants:
`gen_op_impl` first copies every constant complex double operand of a division into a frame slot (a fix for the
`__divdc3` call reading a constant operand wrongly), turning it into an lvalue. In a static initializer the result
is then not a constant. `_Complex float` division and complex double `+ - *` fold.

## Reproducer
```c
static _Complex double q = __builtin_complex(1.0, 1.0) / __builtin_complex(1.0, 2.0);
static _Complex double h = __builtin_complex(1.0, 1.0) / 2.0;
```
| | result |
|---|---|
| gcc -std=gnu2x, clang | accepted |
| tcc -O0, -O1 | `error: initializer element is not constant` (each line) |

Original program: `float__gen_opif/out/cplxdiv.c` (`(1+1i) / (0+0i)`, expected `isinf(real) == 1` as gcc and clang
print). Inside a function the same expression compiles, but to a run-time `__divdc3` call.

## Root cause
Pass: none (frontend constant folding).
- source/frontend/gen/op/op.c:1112-1142 (`gen_op_impl`, `#ifndef TCC_TARGET_X86_64`): for `op == '/'` with a
  complex float operand, every `VT_CONST` complex operand with 8-byte parts is stored to
  `tcc_ir_frame_alloc(...)` and replaced by that `VT_LOCAL | VT_LVAL` slot, even when both operands are constants.
- source/frontend/gen/op/float.c:84 (`gen_opif`): the complex fold requires `c1 && c2`, which no longer holds.
- The mixed real/complex case (op.c:1089-1110) casts the real to complex first and then hits the same spill.
Missing case: both operands constant (fold instead of spilling).

## Regression lock
none

## Likely fix
In op.c:1116 skip the spill when both operands are constants, so `gen_opif` folds. The fold at float.c:114-119 is
the naive `(ac+bd)/(c²+d²)` formula: for `(1+1i)/(0+0i)` it gives NaN, where gcc and clang give an infinity
(C Annex G, as `__divdc3`); fold with the `__divdc3` algorithm (scaling and the infinity recovery) or the
reproducer's expected output changes from "rejected" to a wrong value. Related, open:
docs/bugs/const-real-times-complex-folds-to-nan.md (the `*` fold).

**Fix complexity:** M
