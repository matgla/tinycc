# A `constexpr int` equal to INT_MIN becomes a macro of type long long

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_const_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When the source spelling is not kept (here: a cast), the macro is `-2147483648`, whose C type is long long. sizeof, comparisons and varargs change.

## Reproducer
out/intmin.c:
```c
#pragma yasc
#include <stdio.h>
constexpr int M = (int)0x80000000u;
int main(void) {
  printf("%d\n", (int)sizeof(M));
  printf("%d\n", M < 0u ? 0 : 1);
  return 0;
}
```
Expected `4`, `1`. tcc -O0: `8`, `0`.

| | output |
|---|---|
| expected | `4`, `1` |
| tcc -O0 (front end: every level) | `8`, `0` |

## Root cause
Pass: none (front end, yasc constexpr lowering).
source/frontend/gen/decl/decl.c: yasc_const_decl, line 897 (`"%lld%s"`). The source spelling `(int)0x80000000u` is not kept because yasc_int_spelling_ok (704) refuses the keyword `int`, so the decimal `-2147483648` is used, which C reads as `-` applied to the long long `2147483648` (tccpp.c: yasc_const_define_c).

Missing condition: the generated spelling must have the declared type for every value, including the type's minimum.

## Regression lock
none

## Likely fix
Spell the minimum as `(-2147483647-1)` (likewise `ll`), as a multi-token body. long long minimum was not run.

**Fix complexity:** S
