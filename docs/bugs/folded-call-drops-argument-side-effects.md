# A folded or constant-evaluated call drops the side effects of its arguments

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `unary_funcall_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An argument such as `(n++, 4.0)` leaves a constant on the value stack after emitting code. When the call is then folded
(math builtin) or evaluated at compile time (inline function), the IR is truncated back to before the arguments, and
the `n++` goes with it.

## Reproducer
`out/side2.c` (judge: o0; hosts `3 1 / 3 2 / 8 7`, tcc at every level `3 1 / 3 1 / 8 1`):

```c
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
int n;
__attribute__((noinline)) int a1(int c) { return abs((n++, -3)); }
__attribute__((noinline)) int a2(int c) { double r = sqrt((c && n++, 9.0)); return (int)r; }
__attribute__((noinline)) int a3(int c) { double r = pow(2.0, (n += 5, 3.0)); return (int)r; }
int main(void)
{
  int x = a1(1);
  printf("%d %d\n", x, n);
  x = a2(1);
  printf("%d %d\n", x, n);
  x = a3(1);
  printf("%d %d\n", x, n);
  return 0;
}
```

`out/side_eval.c` (judge: hit; host and -O0 `9 1`; -O1, -O2, -Os `9 0`):

```c
#include <stdio.h>
int n;
static inline int sq(int x) { return x * x; }
__attribute__((noinline)) int g(void) { return sq((n++, 3)); }
int main(void)
{
  int b = g();
  printf("%d %d\n", b, n);
  return 0;
}
```

`out/arg_side.c` has the same with `sqrt((n++, 4.0))` (judge: o0): hosts `2 1 / 9 11 / 3 111`, tcc -O0
`2 0 / 9 10 / 3 110`, -O1, -O2 and -Os `2 0 / 9 0 / 3 100` (the folded `sqrt` at every level, the inline calls from -O1).
In `side2.c` the `abs` call is right: its rollback starts at the first FUNCPARAMVAL only.

Not `stmtexpr-side-effect-lost-in-inlined-call.md`: there the lost effect is in the callee's body, here in the argument.

## Root cause
`source/frontend/gen/builtin/call.c: unary_funcall_body`: line 2519 (`folded`) and line 2331 (`inline_evaled`) set
`next_instruction_index = ir_idx_before_args`. A `VT_CONST` argument value says nothing about the code emitted to
compute it. The abs path (2296) and the expansion path (2902-2914) keep the evaluation and remove only the params.

Missing condition: rolling back the argument span needs that span to hold no side effect.

## Regression lock
none

## Likely fix
NOP only this call's FUNCPARAMVALs (and the sret one), as the expansion path does, and let DCE remove dead argument
code; check jump chains that point into the span.

**Fix complexity:** M
