# C23 digit separators (`1'000'000`) are rejected

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-16 (Sonnet review of `next_nomacro_raw`) · **Reported by:** claude-sonnet-5-5 (verification of the Sonnet 5.5 review)

## Summary
C23 6.4.4.1 allows `'` between the digits of a number. tcc's pp-number loop stops at the `'` and lexes the rest as a
character constant, although tcc's default dialect (`cversion` 202311 without `-ccompat` / `-std=`) and `-std=c23`
claim C23.

## Reproducer
`out/sep2.c`:

```c
#include <stdio.h>
int main(void)
{
  printf("%d\n", 1'000'000);
  return 0;
}
```

| | output |
|---|---|
| gcc -std=c23 | compiles, prints `1000000` |
| tcc (every level, default, `-std=c23`, `-std=gnu23`) | `error: ',' expected` / `missing terminating ' character` |

Judge verdict `error` (the judge's hosts build as gnu17 and reject it too; the output is stated in the program).

## Root cause
Pass: none (preprocessor). `source/frontend/tccpp.c:next_nomacro_raw`, lines 6809-6821: the pp-number loop accepts
identifier characters, `.` and an exponent sign only.

Missing condition: in C23 a `'` followed by a digit or nondigit continues the pp-number (and is dropped before the
number is converted).

## Regression lock
none

## Likely fix
In the loop, when `cversion >= 202311` and `c == '\''` and the next character is alphanumeric or `_`, consume the
quote and go on; keep it in the spelling for `#x` / `-E` and skip it in `parse_number`.

**Fix complexity:** S
