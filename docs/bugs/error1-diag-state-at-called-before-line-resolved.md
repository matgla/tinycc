# `error1` calls `diag_state_at` with `line == 0` before resolving `f->line_num`: deferred bodies ignore `#pragma GCC diagnostic` for warnings without `%i:`

**Status:** open · **Severity:** wrong diagnostic (false warning / missing warning at -O1+) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`, judged "hit") · **Reported by:** Antigravity, 2026-12-16

## Summary

In `source/driver/libtcc.c`, `error1` calls `diag_state_at(s1, fname, line)` (line 1891) before resolving `line` from `f->line_num - ((tok_flags & TOK_FLAG_BOL) && !macro_ptr)` when `line == 0` (lines 1916-1917). Warnings emitted via `tcc_warning_c` without an explicit `%i:` line prefix (such as `-Woverride-init` in `source/frontend/gen/init/initializer.c:771-775`) pass `line == 0` into `diag_state_at_ex`, which returns `&s1->warn_none` (the live option state) on `!line`. At `-O1`, `-O2`, and `-Os`, deferred function bodies are parsed at the end of the translation unit after `#pragma GCC diagnostic pop`, so `error1` evaluates the warning using the post-`pop` live options instead of the `#pragma GCC diagnostic` state at the function's lines.

## Reproducer

`out/t1_diag_pragma_deferred.c` (`// diag: -Woverride-init`, judged `hit`):

```c
// diag: -Woverride-init
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"
__attribute__((noinline)) int f(void)
{
  int a[2] = {[0] = 1, [0] = 2};
  return a[0];
}
#pragma GCC diagnostic pop

int main(void)
{
  return f();
}
```

| compiler / level | output |
|---|---|
| `gcc -O2 -Woverride-init -c`, `clang -O2 -Winitializer-overrides -c`, `tcc -O0` | no warning |
| `tcc -O1`, `-O2`, `-Os` | `6: warning: initializer for element [0] overrides an earlier one` |

Conversely, `out/t1c_diag_pragma_warning_on.c` (`// diag: -Wno-override-init` with `#pragma GCC diagnostic warning "-Woverride-init"` before `f`, judged `hit`) emits the warning at `tcc -O0` (and `gcc -O2 -Wno-override-init -c`) and silently drops it at `tcc -O1`, `-O2`, and `-Os`.

## Root cause

Pass: none (front end, diagnostic filtering in `source/driver/libtcc.c:error1` / `diag_state_at_ex`).
`error1` (`source/driver/libtcc.c:1891`) calls `diag_state_at(s1, fname, line)` while `line` is still `0` for calls without `%i:`, only resolving `line = f->line_num - ((tok_flags & TOK_FLAG_BOL) && !macro_ptr)` later at lines 1916-1917; `diag_state_at_ex` (lines 1429-1430) returns the live `&s1->warn_none` whenever `!line`.
Missing condition: `error1` must pass the resolved effective source line (falling back to `f->line_num - ((tok_flags & TOK_FLAG_BOL) && !macro_ptr)` when `line == 0`) to `diag_state_at` instead of `0`.

## Regression lock

none

## Likely fix

Compute `const int at_line = line ? line : (f ? f->line_num - ((tok_flags & TOK_FLAG_BOL) && !macro_ptr) : 0);` before the `mode == ERROR_WARN` block in `error1` and pass `at_line` to `diag_state_at(s1, fname, at_line)` (keeping `!line` for the `tcc_sys_macro_prev()` check on line 1883).

**Fix complexity:** S
