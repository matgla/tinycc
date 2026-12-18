# `preprocess_skip` leaves `start_of_line` set after `/` or `\` tokens in skipped `#if` groups

**Status:** open · **Severity:** correctness (wrong preprocessor branch at every level) · **Found:** 2026-12-16 (group review of `tccpp.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
In a skipped preprocessor group (`#if 0`, `#elif`, `#else`), `preprocess_skip` only clears `start_of_line` when a case ends with `break;`. Both `case '/':` (when `/` is not followed by `*` or `/`) and `case '\\':` (when `\` is not a line splice, i.e. `handle_bs(&p)` returns `'\\'`) end with `continue;`, leaving `start_of_line = 1`. A `#else`, `#elif`, `#endif`, or `#if` later on the same line is then treated as a directive at start-of-line.

## Reproducer
`out/t03_preprocess_skip_slash.c`:
```c
#include <stdio.h>

__attribute__((noinline)) int f(void) {
    int r = 1;
#if 0
    / #else
    r = 2;
#endif
    return r;
}

int main(void) {
    printf("%d\n", f());
    return 0;
}
```
And `out/t25_preprocess_skip_bs.c` (same with `\ #else` instead of `/ #else`).

| | output (`t03` and `t25`) |
|---|---|
| gcc -O2, clang -O2, clang (ASan, UBSan) | `1` |
| tcc -O0 (judge `o0`) | `2` |

## Root cause
Pass: none (preprocessor).
- `source/frontend/tccpp.c:2183-2196` (`preprocess_skip`, `case '/':`): after `++p; c = handle_bs(&p);`, if `c != '*' && c != '/'`, control falls through to `continue;` without setting `start_of_line = 0;`.
- `source/frontend/tccpp.c:2167-2173` (`preprocess_skip`, `case '\\':`): when `handle_bs(&p)` returns `'\\'` (a stray backslash token, not a line splice), it does `++p; continue;` without setting `start_of_line = 0;`.

Missing condition: `preprocess_skip` must clear `start_of_line` (`start_of_line = 0`) whenever `/` does not open a `/*` or `//` comment and whenever `\` is not a line splice (`handle_bs(&p)` returns `'\\'`).

## Regression lock
none

## Likely fix
In `preprocess_skip` (`source/frontend/tccpp.c`):
- In `case '/':`, set `start_of_line = 0;` in the `else` branch when `c != '*' && c != '/'` (keeping `continue;` because `p` already points to the character after `/`).
- In `case '\\':`, when `c == '\\'`, set `start_of_line = 0;` alongside `++p;`.

**Fix complexity:** S
