# A huge hex float exponent wraps: `0x1p4294967296` is 1.0

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_number`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The binary exponent of a hex floating constant is accumulated in an `int` with no limit. `0x1p4294967296` wraps to
exponent 0 and gives 1.0 instead of infinity; `0x1p-4294967296` gives 1.0 instead of 0. (The accumulation is signed
overflow in the compiler itself.)

## Reproducer
```c
#include <stdio.h>
int main(void)
{
  printf("%a\n", 0x1p4294967296);
  printf("%a\n", 0x1p-4294967296);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `inf` / `0x0p+0` |
| tcc -O0, -O1, -O2, -Os | `0x1p+0` / `0x1p+0` |

## Root cause
Pass: none (lexer).
source/frontend/tccpp.c:6018-6022 (`parse_number`): `exp_val = exp_val * 10 + ch - '0';` on an `int` for every digit.
Missing condition: the exponent saturates (any value beyond about +/-100000 already gives inf / 0).

## Regression lock
none

## Likely fix
`if (exp_val < 100000) exp_val = exp_val * 10 + ch - '0';` (keep reading the digits).

**Fix complexity:** S
