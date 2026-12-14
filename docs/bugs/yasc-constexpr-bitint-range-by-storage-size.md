# A `constexpr _BitInt(N)` is range-checked against its storage bytes, not N bits

**Status:** open · **Severity:** correctness (wrong value) · **Found:** 2026-12-08 (Sonnet review of `yasc_const_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`unsigned _BitInt(4) X = 20` is accepted and X is 20. The macro also has type int, not _BitInt(4).

## Reproducer
out/bit2.c: expected `4` (or a diagnostic), tcc -O0 `20`.
```c
#pragma yasc
#include <stdio.h>
constexpr unsigned _BitInt(4) X = 20;
int main(void) { printf("%d\n", (int)X); return 0; }
```

| | output |
|---|---|
| expected (C23: a diagnostic, or the converted value) | `4` or an error |
| tcc -O0 (front end: every level) | `20`; `sizeof(X)` is `4` (the macro is the int `20`) |

## Root cause
Pass: none (front end, yasc constexpr lowering).
source/frontend/gen/decl/decl.c: yasc_const_decl, lines 875-889 use type_size.

Missing condition: the range check must use the type's precision.

## Regression lock
none

## Likely fix
Check against N bits, or reject _BitInt constants.

**Fix complexity:** S
