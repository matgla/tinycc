# yasc `error.NAME` of a parenthesized number macro is rejected ("error name expected") in a replayed function body

**Status:** open · **Severity:** correctness (valid program rejected, -O1 and up; at -O0 in a `static inline` body) · **Found:** 2026-12-09 (opus verification of the Sonnet review of `pp_error_name` / `macro_number`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
`error.NAME`, where NAME is an object-like macro whose body is one number in parentheses (`#define EZZTOP (250)`, the
form `macro_number` explicitly accepts as "an errno macro"), compiles at -O0 in an ordinary function and gives 250.
In a function body that is saved as a token string and replayed (every function at -O1/-O2/-Os, for inlining and
late re-optimisation; a `static inline` function at -O0 too), the macro was already expanded when the body was saved,
so the replay hands `pp_error_name` the tokens `(` `250` `)`. It accepts a replayed number token but not a
parenthesized one, returns -1 with `tok == '('`, and `error_value` stops with "error name expected".

## Reproducer
```c
#pragma yasc
#include <stdio.h>
#define EZZA 7
#define EZZTOP (250)

__attribute__((noinline)) static !int pick(int w)
{
  if (w == 0)
    return error.EZZA;
  if (w == 1)
    return error.EZZTOP;
  return w;
}

int main(void)
{
  printf("1: %s\n", error_name(pick(1) catch |e| e));
  printf("%d %d\n", (int)error.EZZTOP, (int)error.EZZA);
  return 0;
}
```
(pack program: out/y2.c, a few more lines; out/y1.c is the same with `#define EZZTOP 250` and passes at every level)

| | output |
|---|---|
| stated (no host compiles yasc) | `1: EZZTOP` / `250 7` |
| tcc -O0 | `1: EZZTOP` / `250 7` |
| tcc -O1, -O2, -Os | compile error: `r.c:11: error: error name expected`, `r.c:18: error: error name expected` |

Judge verdict for out/y2.c: `hit` (O1, O2, Os: "compile error"). Smaller, compile only:
`#pragma yasc` / `#define EZZB (251)` / `int f(void) { return (int)error.EZZB; }` fails at -O1 and passes at -O0;
`static inline int g(void) { return (int)error.EZZB; } int f(void) { return g(); }` fails at -O0 as well, which shows
the trigger is the saved-and-replayed body, not an optimisation pass. A non-E name (`#define ZZB (251)`,
`error.ZZB`) fails the same way. `#define EZZB 251` (no parentheses) passes everywhere.

## Root cause
Pass: none (front end, token replay of a saved function body).
- source/frontend/gen/decl/decl.c:1034 `save_function_body` (called at 1312 and 1632 for every function at -O1 and up)
  records the body with its macros expanded.
- source/frontend/tccpp.c:8537-8550 `pp_error_name`: after `next()` it accepts an integer token (8544-8546, "a saved
  body expanded it already") or an identifier (8547-8548); a replayed `( 250 )` is neither, so it returns -1 with
  `tok == '('`.
- source/frontend/gen/expr/yasc_errors.c:211-221 `error_value`: `tok` is not an identifier and `v < 0`, so
  `expect("error name")`.
`macro_number` (tccpp.c:8498-8530) skips the parentheses when it reads the macro from the file; the replay path does
not.

Missing condition: on a replayed body, a parenthesized number `( N )` after `error.` is the expansion of an errno-like
macro and must give N, as `macro_number` does for the unexpanded macro.

## Regression lock
none

## Likely fix
In `pp_error_name`, when `tok == '('` and the input is a replay (`macro_ptr`), read `(`* number `)`* and return the
number (leaving `tok` on the last `)` so the caller's `next()` moves past it), mirroring `macro_number`. Better: save
`error.NAME` unexpanded in `save_function_body` (the name is also lost on replay for an unparenthesized macro, which
only works because `pp_errno_macros` records every E-name).

**Fix complexity:** S
