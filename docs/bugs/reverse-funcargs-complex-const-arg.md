# `-freverse-funcargs` loses the imaginary part of a constant `_Complex double` argument

**Status:** open · **Severity:** correctness (miscompile), only with `-freverse-funcargs` · **Found:** 2026-12-13 (Sonnet review of `unary_funcall_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The right-to-left argument loop is a second copy of the forward one and lacks the step that puts a constant complex
double into a temporary before FUNCPARAMVAL.

## Reproducer
`out/rev2.c` (judge: o0; hosts `39`, tcc -O0, -O1, -O2, -Os `35`). Control without the flag, `out/rev2_ctl.c`: same as the hosts.

```c
// flags: -freverse-funcargs
#include <stdio.h>
#include <complex.h>
__attribute__((noinline)) double f(double _Complex a, int k) { return creal(a) * 10 + cimag(a) + k; }
int main(void)
{
  double r = f(3.0 + 4.0 * I, 5);
  printf("%d\n", (int)r);
  return 0;
}
```

## Root cause
`source/frontend/gen/builtin/call.c: unary_funcall_body`, lines 2186-2243: no counterpart of lines 2061-2131 (by
reading, and by the control: the same call is right in the forward loop). `35` is `3.0 * 10 + 5`: the imaginary part
arrives as 0. By
reading, the loop also lacks the `tcc_ir_codegen_cmp_jmp_set` before `gfunc_param_typed` (2040) and the format,
fortify and objsize argument hooks; none of these has a program here.

Missing condition: a constant complex double argument is materialized on both argument orders.

## Regression lock
none

## Likely fix
Move the materialization into a function and call it from both loops.

**Fix complexity:** S
