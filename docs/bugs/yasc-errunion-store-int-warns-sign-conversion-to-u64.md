# yasc: storing an `int` into a `!int` warns "conversion to 'unsigned long long' from 'int' may change the sign"

**Status:** open · **Severity:** wrong diagnostic (false warning) · **Found:** 2026-12-10 (Sonnet review of `yasc_verify_errors_assign`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
`!int r = v;` with `int v` (and the assignment `r = v;`) gets a -Wsign-conversion warning about a conversion to
`unsigned long long`, the type an error union is lowered to. The source does not convert to any unsigned type: the
value becomes the union's `int` payload. The warning appears in a yasc unit with no -W flag at all (yasc turns
-Wsign-conversion on). `return v;` from a `!int` function does not warn.

## Reproducer
```c
// diag: -Wsign-conversion
#pragma yasc
static !int g(int v) { return v; }
int f(int v);
int f(int v)
{
  !int r = v;
  return (r catch 0) + (g(v) catch 0);
}
```
(out/signw.c)

| | diagnostics |
|---|---|
| expected (no expect comment) | none |
| tcc -O0 (and every level: front end) | `7: warning: conversion to 'unsigned long long' from 'int' may change the sign of the result` |

Judge verdict: `o0`. Without the `// diag:` line, `armv8m-tcc -c` prints the same warning; out/asg2.c's `r = v;`
(line 7) prints it too, before that file's discard error.

## Root cause
Pass: none (front end).
source/frontend/gen/type/assign_check.c:1102-1104, `verify_assign_cast`: `fe_check_conversion(dt, vtop)` runs with
`dt` the error union type (lowered as `VT_LLONG | VT_UNSIGNED`) before `yasc_verify_errors_assign(dt)` at line 1109
turns the value into the union; fe_check_conversion (line 1005) sees int -> unsigned long long and warns.
`yasc_verify_errors_assign` (source/frontend/gen/expr/yasc_errors.c:523) already checks the real conversion,
`gen_assign_cast(&dt->ref->type)` to the payload type. The return path does not warn (not traced why; inference: it
does not go through this conversion check with the union type).
Missing condition: the conversion warnings must be skipped when `dt` is an error union (`type_is_errunion(dt)`).

## Regression lock
none

## Likely fix
In `verify_assign_cast`, do not call `fe_check_conversion` for an error-union destination; the payload check in
`yasc_verify_errors_assign` gives the right warning (e.g. `!short r = v;` narrowing an int).

**Fix complexity:** S
