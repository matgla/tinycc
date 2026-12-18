# `-Wformat-security` misses non-literal format when `first > idx + 1` and no format arguments are passed

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `attr_format_end`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a function declared with `__attribute__((format(printf, 1, 3)))` (a non-format parameter sits between the format string and `...`) is called with a non-literal format string and no variadic format arguments, `-Wformat-security` is silent.

## Reproducer
`out/attr_format_end_sec_gap.c` (`// diag: -Wformat -Wformat-security`):
```c
// diag: -Wformat -Wformat-security
int myp_gap(const char *fmt, int tag, ...) __attribute__((format(printf, 1, 3)));

void test(char *s)
{
    myp_gap(s, 42);    // expect-warning: format not a string literal and no format arguments
    myp_gap(s, 42, 1);
}
```
| compiler | line 6 | line 7 |
|---|---|---|
| gcc -m32 -Wformat -Wformat-security | `warning: format not a string literal and no format arguments` | silent |
| clang -m32 -Wformat -Wformat-security | `warning: format string is not a string literal (potentially insecure)` | silent |
| armv8m-tcc -O0/-O1/-O2/-Os -Wformat -Wformat-security | no warning (judge verdict: `o0`) | silent |

## Root cause
Pass: none (front end, `-Wformat-security`). `source/frontend/gen/expr/attr_checks.c:attr_format_end` line 1294 checks `if (fc->nonliteral && fc->first && nb_args <= fc->idx)`. For `myp_gap(s, 42)`, `nb_args == 2`, `fc->idx == 1`, and `fc->first == 3`, so `2 <= 1` is false even though zero arguments start at `fc->first`.

Missing condition: `-Wformat-security` applies when no format arguments are passed, i.e. `nb_args < fc->first`, not `nb_args <= fc->idx`.

## Regression lock
none

## Likely fix
In `source/frontend/gen/expr/attr_checks.c:1294`, replace `nb_args <= fc->idx` with `nb_args < fc->first`.

**Fix complexity:** S
