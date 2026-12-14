# In `#if`, a hex/octal constant above INT_MAX is unsigned: `-1 < 0x80000000` is false

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_number`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a preprocessor expression every integer constant has type `intmax_t` unless it has a `u` suffix or does not fit
`intmax_t`. `parse_number` first applies the target's int/unsigned rule (hex/octal `0x80000000..0xffffffff` becomes
unsigned), and the `#if` path then keeps that "unsigned" for the 64-bit type. `-1 < 0x80000000` compares as unsigned
and is false; decimal `2147483648` and `0x80000000LL` are right.

## Reproducer
```c
#include <stdio.h>
int main(void)
{
#if -1 < 0x80000000
  printf("hex signed\n");
#else
  printf("hex unsigned\n");
#endif
#if -1 < 037777777777
  printf("oct signed\n");
#else
  printf("oct unsigned\n");
#endif
#if 0xffffffff - 0x100000000 < 0
  printf("neg\n");
#else
  printf("pos\n");
#endif
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `hex signed` / `oct signed` / `neg` |
| tcc -O0, -O1, -O2, -Os | `hex unsigned` / `oct unsigned` / `pos` |

`armv8m-tcc -E`: `#if -1 < 2147483648`, `#if -1 < 0x80000000LL` and `#if -1 < 4294967296` are taken; `#if -1 <
0x80000000` and `#if (0x80000000 - 0x80000001) < 0` are not.

## Root cause
Pass: none (preprocessor).
source/frontend/tccpp.c:6428-6431 (`parse_number`, non-decimal): `else if (n >= 0x80000000U) ucount = 1;` (the C rule
for a 32-bit int); then tccpp.c:6444-6450: `if (pp_expr) tok = ucount ? TOK_CULLONG : TOK_CLLONG;` uses that widened
`ucount`, not the suffix (`wb_uns`, saved at 6401).
Missing condition: in `#if`, a constant is unsigned only with a `u` suffix or when its value is >= 2^63.

## Regression lock
none

## Likely fix
At tccpp.c:6450: `tok = (wb_uns || n >= 0x8000000000000000ULL) ? TOK_CULLONG : TOK_CLLONG;`

**Fix complexity:** S
