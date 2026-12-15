# `__builtin_return` in an auto-inlined body returns from the caller

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `unary_builtin_alloca`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`__builtin_return(result)` returns from the function that contains it (GCC also refuses to inline a function that uses
it). tcc's inline gates exclude a body that uses `__builtin_apply_args` (`inline_body_has_apply_args`), but not one
that uses `__builtin_return`. At -O2/-Os a small `static inline` helper that ends in `__builtin_return(...)` is
expanded into its caller, and the `gen_return_value_now()` that `unary_builtin_alloca` emits for it
(`source/frontend/gen/builtin/fp.c:190-207`) then returns from the caller, skipping the rest of the caller's body.

## Reproducer

`out/ret_inl2.c` (stated output: clang has no `__builtin_apply`; the expected lines follow GCC's semantics and agree
with tcc -O0):

```c
// expect: after 42
// expect: 1042
// expect: after 0
// expect: 1000
#include <stdio.h>
__attribute__((noinline)) int twice(int x) { return 2 * x; }
static inline int forward(void *args, int go)
{
  if (go)
    __builtin_return(__builtin_apply((void (*)())twice, args, 16));
  return 0;
}
__attribute__((noinline)) int entry(int x, int go)
{
  void *a = __builtin_apply_args();
  int r = forward(a, go);
  printf("after %d\n", r);
  return r + 1000;
}
int main(void)
{
  printf("%d\n", entry(21, 1));
  printf("%d\n", entry(21, 0));
  return 0;
}
```

| build | output |
| --- | --- |
| stated (GCC semantics), tcc -O0, tcc -O1 | `after 42` / `1042` / `after 0` / `1000` |
| tcc -O2, -Os | `42` / `after 0` / `1000` |

At -O2 `entry(21, 1)` returns 42 straight from the expanded `__builtin_return`: no `after 42`, and the `+ 1000` is
skipped.

## Root cause

Pass: none (frontend inliner). `inline_body_has_apply_args` (`source/frontend/gen/inline/analysis.c:229-250`) looks
for `TOK_builtin_apply_args`, `TOK_builtin_longjmp` and `TOK_builtin_setjmp` only; it is the test the auto-inline gate
(`source/frontend/gen/builtin/call.c:2789`), the auto-inline registration (`source/frontend/gen/decl/decl.c:1202`,
1335, 1425, 1469, 2767) and `called_once_body_ok` (`source/frontend/gen/inline/emit.c:807`) use. A body with
`TOK_builtin_return` passes all of them. That the expansion is what moves the return is shown by the output (the
caller's `printf` and `+ 1000` are skipped); which of the registration sites admitted `forward` was not narrowed.

Missing condition: a body that uses `__builtin_return` must not be expanded into another function.

## Regression lock

None.

## Likely fix

Add `TOK_builtin_return` (and `TOK_builtin_apply`, whose block layout belongs to the enclosing frame's call) to the
token test in `inline_body_has_apply_args`, which every inline route already calls; check the always_inline route
(`call.c:2584-2598`) too, which does not call it.

**Fix complexity:** S
