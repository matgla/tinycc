# A constant-argument call to a body that takes `&&label` fails to compile at -O1+

**Status:** open · **Severity:** correctness (valid program rejected) · **Found:** 2026-12-07 (review of define_global_function) · **Reported by:** Sonnet 5.5 (Claude Code)

**Fix complexity:** S

## Summary
`try_inline_const_eval` parses the callee's saved body inside the caller. A `&&label` in that body pushes a
forward label into the caller, which nothing defines: `error: label 'b' used but not defined`.

## Reproducer
Program: `out/m.c`, judged "hit". The `static inline` form is `out/s.c`, also "hit".

```c
#include <stdio.h>
static int jt(int x) { void *p = x ? &&a : &&b; goto *p; a: return 1; b: return 2; }
__attribute__((noinline)) static void g(void) {
  printf("%d\n", jt(0));
}
int main(void) { g(); return 0; }
```
-O0 and the hosts print `2`. -O1, -O2, -Os: compile error. The same happens with `static inline` (`out/s.c`).
With non-constant arguments only, the program compiles.

## Root cause
`source/frontend/gen/inline/const_eval.c: try_inline_const_eval` admits any body that is `VT_INLINE`,
`func_auto_inline` or `func_eval_only_inline`; it tests `inline_body_has_side_effects` but not labels-as-values.
gdb on the reproducer shows `label_push` called from `try_inline_const_eval` while `funcname` is `g`.
`define_global_function` (decl.c:1203, 1335, 1424, 1471) hands it such bodies without a label test either.
The call-site expansion in `builtin/call.c` does test (`inline_scan_body_features`, `has_addr_of_label`).

Missing condition: a body that takes the address of a label must not be parsed inside another function.

## Regression lock
None.

## Likely fix
In `try_inline_const_eval`, call `inline_scan_body_features(fn->func_str, ...)` and return 0 when
`has_addr_of_label` is set.
