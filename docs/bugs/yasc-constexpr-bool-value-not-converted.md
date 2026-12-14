# `constexpr _Bool T = 5;` defines T as 5

**Status:** open · **Severity:** correctness (wrong value) · **Found:** 2026-12-08 (Sonnet review of `yasc_const_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A bool constant accepts 0..255 and the macro keeps the number.

## Reproducer
out/bool.c:
```c
#pragma yasc
#include <stdio.h>
constexpr _Bool T = 5;
int main(void) { printf("%d\n", T); return 0; }
```
Expected `1` (or a diagnostic). tcc -O0: `5`.

| | output |
|---|---|
| expected | `1` or an error |
| tcc -O0 (front end: every level) | `5` |

## Root cause
Pass: none (front end, yasc constexpr lowering).
source/frontend/gen/decl/decl.c: yasc_const_decl, lines 882-885: bool is range-checked by its byte size.

Missing condition: a bool constant's value must be 0 or 1.

## Regression lock
none

## Likely fix
For VT_BOOL reject `value > 1` (and do not keep a source spelling that is not 0 or 1).

**Fix complexity:** S
