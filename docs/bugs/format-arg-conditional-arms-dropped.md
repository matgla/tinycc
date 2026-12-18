# `-Wformat` drops conditional format arms passed through a `format_arg` function

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `attr_format_end`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Passing a conditional expression of string literals through a `__attribute__((format_arg(1)))` call (e.g. `myp(mygt(c ? "%s" : "%d"))`) produces neither `-Wformat` missing-argument warnings nor `-Wformat-security`.

## Reproducer
`out/attr_format_end_fa_cond.c` (`// diag: -Wformat -Wformat-security`):
```c
// diag: -Wformat -Wformat-security
const char *mygt(const char *s) __attribute__((format_arg(1)));
int myp(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

void test(int c)
{
    myp(mygt(c ? "%s" : "%d")); // expect-warning: format '%s' expects a matching 'char *' argument
}
```
| compiler | line 7 |
|---|---|
| gcc -m32 -Wformat -Wformat-security | warns for `%s` and `%d` (`expects a matching 'char *'` / `'int' argument`) |
| clang -m32 -Wformat -Wformat-security | warns for `%s` and `%d` (`more '%' conversions than data arguments`) |
| armv8m-tcc -O0/-O1/-O2/-Os -Wformat -Wformat-security | no warning (judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Wformat`). In `source/frontend/gen/expr/attr_checks.c`, `attr_format_arg` (lines 1227-1234) only propagates `fmt_vtop_literal()` for `fc->fa_idx` and ignores `fmt_vtop_cond()`, leaving `fc->fa_str` NULL while `fmt_cap.seen` stays `1` from the inner string literals. The outer `attr_format_arg` then sees neither `fmt_vtop_cond()` nor `fmt_vtop_literal()` and, because `seen` is non-zero (line 1260), does not even set `fc->nonliteral`, so `attr_format_end` runs zero arms and emits no warning.

Missing condition: `format_arg` propagation (`attr_format_arg` / `attr_format_end` / `attr_call_result`) must preserve conditional format arms (`fmt_vtop_cond()`) across a `format_arg` call, or mark `nonliteral` when arms cannot be preserved.

## Regression lock
none

## Likely fix
Allow `FmtCheck` / `fmt_cap` to carry `FmtArms` through `fa_pending` (like `attr_format_cond_end` / `attr_format_arg`) when `fmt_vtop_cond()` holds at `fc->fa_idx`.

**Fix complexity:** M
