# inline_body_scan_names keeps a `for`-declared name open after a braceless `for` inside a statement expression

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `inline_body_scan_names`) · **Reported by:** claude-sonnet-5-5

## Summary

An inline function A reads the global `x` after a braceless `for (int x = ...)` that sits inside a statement expression `({ ... })`. When another
inline function B with a local (or parameter) `x` calls A, and B is expanded into its caller, A's `x` binds to B's `x`. The scan believes the
`for`'s `x` is still declared and does not mark the name free, so the nested expansion is allowed. Wrong code at -O2 and -Os.

## Reproducer

Path: `~/.cache/tinycc-review/batch2/inline_body_scan_names/out/s1.c`

```c
#include <stdio.h>
int x = 100;
static inline int A(int k) { return ({ int r = k; for (int x = 0; x < 2; x++) r += x; r + x; }); }
static inline int B(int k) { int x = 7; return A(k) + x; }
__attribute__((noinline)) int run(int k) { return B(k); }
int main(void) { printf("%d\n", run(1)); return 0; }
```

clang (ASan/UBSan, -O2), gcc -O2 and tcc -O0 print `109`; tcc -O2 and -Os print `16` (A's `r + x` read B's 7). Judged: hit.
Controls: the same A without the statement expression (`s2.c`), or with the `for` body in braces (`s3.c`), is refused (not inlined) and prints `109`.
Pass: the inliner (token replay), refusal decided by `inline_body_free_names_unsafe` -> `inline_body_scan_names`.
At the top level (A called straight from run) `inline_body_shadowed_ident` refuses; only a nested expansion reaches the scan alone.
Not a known bug in docs/bugs/README.md.

## Root cause

`source/frontend/gen/inline/analysis.c`, `inline_body_scan_names`, the `;` case (733-743). A name declared in a `for` header is closed by the first
`;` at the for's own brace depth, but only `if (pd == 0)` (736). Inside `({ ... })` the paren depth is 1, so the `;` never closes it, and the
`for` header is recognised anyway (`for_header_start`, 682, needs no `pd == 0`). The name stays INL_NAME_OPEN (set at 835) until the
statement expression's `}`, and the later `x` is read as the declared one instead of FREE.

Missing condition: **a braceless `for`'s declared name is closed at the end of the for statement, whatever the paren depth the statement sits at (relative to the for's own paren depth)**.

## Regression lock

None.

## Likely fix

Record the paren depth of the `for` with `for_bd` (a `for_pd`) and close at the first `;` where `bd == for_bd && pd == for_pd`; or, simpler, do not
recognise a `for` header at `pd > 0` (the name then counts as a use, FREE).

**Fix complexity:** S

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.
