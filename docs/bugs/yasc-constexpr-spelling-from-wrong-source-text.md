# A constexpr's value is taken from the first `NAME =` on its source line, even in a comment or another arm

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_const_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The checked value is dropped and the macro is built from re-read source text, found by `strstr`.

## Reproducer
out/cmt.c: expected `6`, tcc -O0 `5`.
```c
#pragma yasc
#include <stdio.h>
/* was: A = 5; */ constexpr int A = 6;
int main(void) { printf("%d\n", A); return 0; }
```
out/cif.c: expected `2`, tcc -O0 `1`.
```c
#pragma yasc
#include <stdio.h>
constexpr if (0) { constexpr int A = 1; } else { constexpr int A = 2; }
int main(void) { printf("%d\n", A); return 0; }
```
Related, a rejected valid program (out/cmt2.c): `constexpr int A = 7 /* 3 */;` gives "pointer expected" at the use: the comment's `/ *` become tokens of the macro.

| | output |
|---|---|
| expected | cmt.c `6`; cif.c `2`; cmt2.c `7` |
| tcc -O0 (front end: every level) | cmt.c `5`; cif.c `1`; cmt2.c rejected: `cmt2.c:7: error: pointer expected` |

## Root cause
Pass: none (front end, yasc constexpr lowering).
source/frontend/gen/decl/decl.c: yasc_const_decl, lines 917-940; yasc_int_spelling_ok (704) accepts `/` `*`.

Missing condition: the text kept as the macro must be the very tokens that were evaluated.

## Regression lock
none

## Likely fix
Build the spelling from the parsed token positions, not by searching the line; at least reject comments and check that the text evaluates to `value`. yasc_const_aggr_decl, float and str paths search the same way (not run).

**Fix complexity:** M
