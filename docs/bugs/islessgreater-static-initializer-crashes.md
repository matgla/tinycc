# `__builtin_islessgreater` of constants crashes the compiler in a file-scope initializer

**Status:** open · **Severity:** compiler crash / rejects valid · **Found:** 2026-12-13 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`islessgreater` has no constant fold: it always emits `__aeabi_*cmp*` calls. At file scope armv8m-tcc segfaults; in
a function-local `static` it says "initializer element is not constant". The other comparison builtins
(isless, isgreater, isunordered, ...) work there.

## Reproducer
`out/g.c`:
```c
#include <stdio.h>
static int a = __builtin_islessgreater(1.0, 2.0);
int main(void) {
  printf("%d\n", a);
  return 0;
}
```
| | result |
|---|---|
| gcc, clang | `1` |
| tcc -O0, -O1, -O2, -Os | exit 139 (SIGSEGV) |

`out/m.c` (`static const double t[2] = {__builtin_islessgreater(1.0f, 1.0f) + 0.5, 2.0};` at file scope): same
crash (hosts `0.5 2`). `out/l.c` (`static int a = ...` inside `main`): `l.c:3: error: initializer element is not constant`.

Judge: `error` for all three; every level fails the same way.

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp.c:864-916, `unary_builtin_fp`: the `cmp_op == 0` branch calls
`gen_builtin_libcall` unconditionally. gdb: the fault is in `gen_builtin_libcall` (source/frontend/gen/builtin/misc.c:127), called from
`unary_builtin_fp`. Its first line reads `tcc_state->ir->next_call_id`; that `ir` is null at file scope is an inference.
`static int a = __builtin_isnan(*(float *)0x1000);` (not a constant, so invalid) crashes tcc too instead of giving an error.

Missing condition: constant operands must be folded (no code emitted) before any libcall is generated.

## Regression lock
none

## Likely fix
Make `gen_builtin_libcall` report "initializer element is not constant" when there is no IR, and fold when both operands are constants (as isunordered does at lines 761-774): `x < y || x > y`.

**Fix complexity:** S
