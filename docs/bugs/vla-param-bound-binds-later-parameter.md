# An inner VLA parameter bound is resolved with later parameters in scope

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `post_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A non-outermost VLA bound of a parameter (`int a[][n]`) is saved as tokens and replayed at function entry, when every
parameter is in scope. A name in the bound that a later parameter shadows (`int a[][n], int n`) then binds to that later
parameter instead of the outer declaration visible where the bound was written (C11 6.2.1p4: a parameter's scope begins
after its declarator). The array's size, and so every index and `sizeof` through it, is wrong.

## Reproducer
```c
#include <stdio.h>
enum { N = 2 };
__attribute__((noinline)) int f(int k, int a[][k + N], int N)
{
  return (int)sizeof(a[0]) * 100 + N;
}
int main(void)
{
  static int m[64];
  printf("%d\n", f(1, (void *)m, 7));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan) | `1207` |
| tcc -O0, -O1, -O2, -Os | `3207` |

tcc uses the parameter `N` (7): `(1 + 7) * 4 = 32`. Pack program a2.c (`int n = 2; f(int a[][n], int n)`) prints 810 on
the hosts and -2147476777 at tcc -O0 and -O1. Judge verdict `o0` for both.

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/declarator.c:551-557: the bound's tokens are saved (`skip_or_save_block`), not resolved;
  698-700 keep them in `s->vla_array_str` for an inner dimension.
- source/backend/generators/function.c:2075-2111 (`func_vla_arg_code`, called from `func_vla_arg`): replays the tokens
  at function entry, where all parameters are already declared, so name lookup sees later parameters. (Cause read from
  the source; consistent with the outputs, no patched build.)

Missing condition: identifiers in a saved parameter bound must resolve to what was visible at the point the bound was
written.

## Regression lock
none

## Likely fix
While replaying the bound of parameter i, hide parameters i+1.. (or resolve the identifiers to their Syms when the
tokens are saved). The outermost-dimension path (`vla_param_exprs`, function.c:2148-) has the same replay and needs the
same treatment.

**Fix complexity:** M
