# A signed constexpr accepts an unsigned 64-bit value above its range and becomes negative

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-08 (Sonnet review of `yasc_const_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`constexpr int X = 0xffffffffffffffffULL;` defines X as -1 although the range check is meant to reject it.

## Reproducer
out/u64.c (its `// expect: rejected` stands for the diagnostic): tcc -O0 accepts and prints `-1`.
```c
#pragma yasc
#include <stdio.h>
constexpr int X = 0xffffffffffffffffULL;
int main(void) { printf("%d\n", X); return 0; }
```

| | output |
|---|---|
| expected | a diagnostic (value out of range) |
| tcc -O0 (front end: every level) | accepted, prints `-1` |

## Root cause
Pass: none (front end, yasc constexpr lowering).
source/frontend/gen/decl/decl.c: yasc_const_decl, lines 871 and 887-889: the value is held in int64_t and the signed check ignores `et`'s signedness.

Missing condition: an unsigned initializer above the signed maximum must be rejected.

## Regression lock
none

## Likely fix
If `et` is unsigned and `value < 0`, error for a signed declared type.

**Fix complexity:** S
