# `tcc_implied_warnings` enables `-Wunused-parameter` under `-Wextra -Wall -Wno-unused`

**Status:** open · **Severity:** wrong diagnostic (false `-Wunused-parameter` warning after `-Wno-unused`) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

With `-ccompat -Wextra -Wall -Wno-unused` (or `-Wno-unused -Wextra -Wall`), TCC emits `-Wunused-parameter` even though `-Wno-unused` was passed and GCC suppresses `-Wunused-parameter`. `tcc_implied_warnings` checks `((s->warn_unused | s->warn_all) & WARN_ON)`, so `-Wall`'s `warn_all` still triggers the `-Wextra` unused-parameter implication after `-Wno-unused` turned `warn_unused` off.

## Reproducer

`out/p2_implied_unused_after_wno_unused.c` (`// diag: -Wextra -Wall -Wno-unused`):

```c
// diag: -Wextra -Wall -Wno-unused
__attribute__((noinline)) int f(int x)
{
  return 1;
}
int main(void)
{
  return f(2);
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -c -Wextra -Wall -Wno-unused` | no warning (rc 0) |
| `armv8m-tcc -c -ccompat -Wextra -Wall -Wno-unused` (judge `o0`) | `2: warning: unused parameter 'x'` (rc 0) |

## Root cause

Pass: none (CLI option post-processing).
In `source/driver/libtcc.c`:
- `set_flag` (lines 4566-4573) handles `-Wno-unused` by clearing `warn_unused` and `WD_UNUSED` options, leaving `warn_all` set and `WD_EXTRA_UNUSED` (`unused-parameter`, `unused-but-set-parameter`) untouched.
- `tcc_implied_warnings` (line 4011) tests `if ((p->flags & WD_EXTRA_UNUSED) && (s->warn_extra & WARN_ON) && ((s->warn_unused | s->warn_all) & WARN_ON))` without checking whether `-Wno-unused` explicitly disabled `-Wunused`.

Missing condition: `tcc_implied_warnings` must not let `s->warn_all` imply `-Wunused` for `WD_EXTRA_UNUSED` when `warn_unused` was explicitly turned off by `-Wno-unused`.

## Regression lock

none

## Likely fix

In `tcc_implied_warnings`, compute `no_unused` for `warn_unused` (just like `no_extra` for `warn_extra`: `warn_user_test(s, p - options_W) && !(s->warn_unused & WARN_ON)`), and require `!no_unused` in the `s->warn_all & WARN_ON` branch at line 4011.

**Fix complexity:** S
