# `tcc_implied_warnings` skips `-Wsign-conversion` when `-Wno-error=sign-conversion` precedes `-Wconversion`

**Status:** open · **Severity:** wrong diagnostic (missing `-Wsign-conversion` / `-Wunused-parameter` warning) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

Passing `-Wno-error=sign-conversion` before `-Wconversion` (or `-Wno-error=unused-parameter` before `-Wextra -Wall`) in C mode (`-ccompat`) causes `tcc_implied_warnings` to skip enabling the implied warning. `set_flag` sets `s->warn_sign_conversion = WARN_NOE` (with `WARN_ON == 0`) and marks `warn_user` for that option; `tcc_implied_warnings` then skips every option with `warn_user_test` set, leaving `WARN_ON` unset so the warning is silently suppressed.

## Reproducer

`out/p1_implied_wno_error_sign_conv.c` (`// diag: -Wno-error=sign-conversion -Wconversion -Werror`):

```c
// diag: -Wno-error=sign-conversion -Wconversion -Werror
__attribute__((noinline)) int f(unsigned x)
{
  return x; // expect-warning: may change the sign of the result
}
int main(void)
{
  return f(1u);
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -c -Wno-error=sign-conversion -Wconversion -Werror` | `warning: conversion to 'int' from 'unsigned int' may change the sign of the result [-Wsign-conversion]` (rc 0) |
| `armv8m-tcc -c -ccompat -Wno-error=sign-conversion -Wconversion -Werror` (judge `o0`) | no warning, no output (rc 0) |

## Root cause

Pass: none (CLI option post-processing).
In `source/driver/libtcc.c`:
- `set_flag` (lines 4531-4555) handles `-Wno-error=sign-conversion` by setting `*f = (*f & WARN_ON) | WARN_NOE` (`WARN_NOE` alone when not yet enabled) and calling `warn_user_set(s, p - flags)`.
- `tcc_implied_warnings` (lines 4002-4012) checks `if (warn_user_test(s, p - options_W)) continue;` unconditionally before applying `-Wconversion -> -Wsign-conversion` and `-Wextra + (-Wunused | -Wall) -> WD_EXTRA_UNUSED`.

Because `-Wno-error=<opt>` only constrains severity and does not disable `<opt>`, `WARN_ON` remains 0 and `error1` (`libtcc.c:1900`) drops the warning.

Missing condition: `tcc_implied_warnings` must still propagate `WARN_ON` (preserving `WARN_NOE` / `WARN_ERR`) when a `warn_user_test` entry only set severity (`*f == WARN_NOE`) rather than explicitly disabling the warning.

## Regression lock

none

## Likely fix

Track whether the user explicitly enabled/disabled the warning (e.g. a separate bit or checking `*f == WARN_NOE`), and in `tcc_implied_warnings` set `WARN_ON` (keeping `WARN_NOE` from `*f`) when `-Wno-error=` was the only prior mention of the option.

**Fix complexity:** S
