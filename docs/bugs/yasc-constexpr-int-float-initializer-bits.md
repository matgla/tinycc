# An integer `constexpr` with a floating initializer takes the float's bit pattern as its value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_const_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`constexpr int A = 1.0f;` compiles, and A is 1065353216.

## Reproducer
out/flt.c:
```c
#pragma yasc
#include <stdio.h>
constexpr int A = 1.0f;
constexpr long long B = 2.0;
int main(void) { printf("%d\n", A); printf("%lld\n", B); return 0; }
```
Expected `1`, `2` (or a diagnostic). tcc -O0: `1065353216`, `4611686018427387904`. Front end; no pass involved.

| | output |
|---|---|
| expected | `1`, `2` or an error |
| tcc -O0 (front end: every level) | `1065353216`, `4611686018427387904` |

## Root cause
Pass: none (front end, yasc constexpr lowering).
source/frontend/gen/decl/decl.c: yasc_const_decl, lines 868-871: `value = vtop->c.i` is read without looking at `vtop->type`.

Missing condition: the initializer of an integer constexpr must be of integer type (or be converted to the declared type) before `c.i` is read.

## Regression lock
none

## Likely fix
After expr_const1, error out unless `et` is an integer type.

**Fix complexity:** S
