# `tcc_in_sys_header` ignores system-header macros, causing false `-Wempty-body` / `-Wunused-*` warnings

**Status:** open · **Severity:** wrong diagnostic (false warning on system-header macro expansions) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

Macros defined in a system header (such as `#pragma GCC system_header` or `# 1 "sys.h" 3`) that expand in user code to constructs checked by `fe_check_on` (`-Wempty-body`, `-Wdangling-else`, `-Wparentheses`, `-Wimplicit-fallthrough`, `-Wswitch`, `-Wshadow`) or `uu_in_sys` (`-Wunused-variable`, `-Wunused-label`, etc.) emit false warnings when `-Wsystem-headers` is off.

## Reproducer

`out/p5_sys_macro_fe_unused.c` (`// diag: -Wempty-body -Wunused-variable`):

```c
// diag: -Wempty-body -Wunused-variable
# 1 "sys.h" 3
#define SYS_EMPTY(x) do { if (x) ; } while (0)
#define SYS_UNUSED() do { int _u = 1; (void)0; } while (0)
# 6 "p5_sys_macro_fe_unused.c"
__attribute__((noinline)) int f(int x)
{
  SYS_EMPTY(x);
  SYS_UNUSED();
  return x;
}
int main(void)
{
  return f(1);
}
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -Wempty-body -Wunused-variable -c` | no warning (rc 0) |
| `armv8m-tcc -O0, -O1, -O2, -Os` (judge `o0`) | `8: warning: suggest braces around empty body in an 'if' statement` and `9: warning: unused variable '_u'` (rc 0) |

## Root cause

Pass: none (preprocessor / frontend diagnostic suppression).
- `tcc_in_sys_header` (`source/driver/libtcc.c:2242-2260`) checks only whether the current `BufferedFile` / `diag_replay_file` is a system header (`f->sys` / `diag_sys_at`), without consulting `tcc_sys_macro_prev()` / `tcc_sys_macro_here()`.
- Both `fe_check_on` (`source/frontend/gen/core/suppress.c:107`) and `uu_in_sys` (`source/frontend/gen/core/unused.c:152`) rely on `tcc_in_sys_header()` to suppress warnings from system headers, and then emit via `%i:` (`tcc_warning_c` with explicit line) or `tcc_warning_once_at` (`at_line != 0`).
- `error1` (`source/driver/libtcc.c:1883`) and `diag_vwarn_once` (`source/driver/libtcc.c:2293`) check `tcc_sys_macro_prev()` only when `line == 0` / `at_line == 0`, so passing the explicit line bypasses the system-macro suppression.

Missing condition: `tcc_in_sys_header` (when `macro_stack` is active, or via `tcc_sys_macro_prev()` / `tcc_sys_macro_here()` for the callers) must return 1 when the tokens originate from a system-header macro expansion and `-Wsystem-headers` is off.

## Regression lock

none

## Likely fix

Check `tcc_sys_macro_prev()` (or `tcc_sys_macro_here()` at declaration/token time for `unused.c` and `fe_check_on`) in `tcc_in_sys_header()` when `macro_stack` is non-NULL and `!s1->warn_system_headers` (being careful with `diag_replay_file` / inline expansions where `macro_stack` replays a saved body rather than a system-header macro).

**Fix complexity:** S
