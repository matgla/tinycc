# `va_start(ap, expr)` evaluates `expr`

**Status:** open · **Severity:** correctness (side effects C23 forbids) · **Found:** 2026-12-04 (review of the C23 one-argument `va_start` fix, batch q7) · **Reported by:** claude-opus-5-5

## Summary

C23 7.16.1.4: the arguments of `va_start` after the first are "not used by the macro and will not be expanded or
evaluated". tinycc's ARM `TOK_builtin_va_start` parser (`source/frontend/gen/expr/primary.c`) parses them with
`expr_eq()` and then `vpop()`s the value, but the code is generated while parsing, so a call in that position runs.
Before C23 the second argument had to be the last named parameter, so no valid program could notice; with the C23
variadic form it can. Pre-existing: the two-argument parser before the one-argument fix (`parse_builtin_params(0,
"ee")`) evaluated it too.

## Reproducer

```c
#include <stdarg.h>
#include <stdio.h>
static int cnt;
static int f(void) { cnt++; return 0; }
static int g(int n, ...)
{
  va_list ap;
  va_start(ap, f());
  int v = va_arg(ap, int);
  va_end(ap);
  return v + n;
}
int main(void) { int r = g(1, 41); printf("%d %d\n", r, cnt); return 0; }
```

Expected (gcc 16 and clang, `-std=c23`): `42 0`. tinycc `-O2 -std=c23`: `42 1`.

## Likely fix

Parse the arguments after the first under `nocode_wanted++` / `--` (they are still parsed, so a syntax error is still
reported), then `vpop()`.

## Regression lock

None.

**Fix complexity:** S (estimate by claude-opus-5-5)
