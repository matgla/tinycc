# C23 `[[attr]]` after an array or function declarator (`int a[3] [[x]];`, `int f(int) [[x]];`) is rejected

**Status:** open · **Severity:** rejects-valid (compile error; gcc and clang accept) · **Found:** 2026-12-11 (Sonnet review of `parse_c23_attribute`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C23 6.7.7.1 allows an attribute-specifier-sequence after the `]` of an array declarator and after the `)` of a
function declarator (it appertains to the array / function type). tcc calls `parse_c23_attribute` in a declarator
only right after the declared identifier (declarator.c:1848-1849, `int a [[x]] [3];` works), so a `[[` after `]`
is parsed as another array dimension and a `[[` after `)` as an unsupported K&R `int c()[]` suffix. A valid program
does not compile.

## Reproducer
```c
#include <stdio.h>
int arr3[3] [[vendor::x]];
int main(void) { printf("%d\n", (int)sizeof(arr3)); return 0; }
```
(out/r4.c). Also out/r5.c (`int arr4[2][3] [[vendor::x]];`), out/r2.c (`int add1(int) [[vendor::x]];`), out/r3.c,
out/r1.c (adds `int (*fp)(int) [[vendor::x]];`).

| | r4.c | r2.c |
|---|---|---|
| gcc 16 -m32 -O2, clang 23 -m32 -O2 | `12` | `3` |
| tcc -O0 (and every level: front end) | `r4.c:2: error: expression expected before '['` | `r2.c:2: error: ']' expected (got "[")` |

Judge verdict `error` for r1-r5 (verifier, 2026-12-11).

## Root cause
Pass: none (front end, every level). `post_type` (source/frontend/gen/decl/declarator.c:211): its array branch
(`else if (tok == '[')`, line 480) skips the `]` (line 638) and recurses into `post_type` (line 640), which takes the
next `[` as a new dimension; its function branch, after the parameter list, takes a `[` as the old `int c()[]`
suffix (`next(); skip(']')`, ~line 448) and fails on the second `[`. Neither tries `parse_c23_attribute` first.

Missing condition: after each array `]` and function `)` suffix of a declarator, a `[[` must be parsed as an
attribute-specifier-sequence, not as a further suffix.

## Regression lock
none

## Likely fix
In `post_type`, after the function suffix's parameter list and after the array suffix's `skip(']')` (before the
recursive call), call `parse_c23_attribute(ad)` when `tok == '['` (it puts a lone `[` back itself); attributes that
appertain to the type may be ignored with -Wignored-attributes.

**Fix complexity:** S
