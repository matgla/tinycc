# Leaving system-header mode via `# N "file"` (without flag `3`) stays suppressed in `tcc_sys_file`

**Status:** open · **Severity:** wrong diagnostic (missed warning in user code after system line marker) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When a preprocessed file enters system-header mode with `# 1 "file" 3` and later leaves system-header mode for the same filename with `# 5 "file"` (without flag `3`), `pp_line_marker` clears `file->sys = 0`, but `tcc_sys_mark_file` / `tcc_sys_file` still treat `"file"` as a system header from line 1 to infinity, silently suppressing warnings in subsequent non-system code.

## Reproducer

`out/p2_sys_header_line_leave.c` (`// diag: -Wunused-variable`):

```c
// diag: -Wunused-variable
# 1 "p2_sys_header_line_leave.c" 3
static inline int sys_f(void) { int a = 1; return 0; }
# 5 "p2_sys_header_line_leave.c"
__attribute__((noinline)) int user_f(void) {
  int unused_user = 1; // expect-warning: unused variable 'unused_user'
  return 0;
}
int main(void) { return sys_f() + user_f(); }
```

| compiler / flags | output |
|---|---|
| `gcc -Wunused-variable -c` | `6: warning: unused variable 'unused_user'` (rc 0) |
| `armv8m-tcc -O0, -O1, -O2, -Os -Wunused-variable -c` (judge `o0`) | no warning (rc 0) |

## Root cause

Pass: none (preprocessor / diagnostic system-header tracking).
- `pp_line_marker` (`source/frontend/tccpp.c:5266-5268`) sets `file->sys = !!(flags & 8)` and calls `tcc_sys_mark_file(s1, file->filename, line)` when flag `3` is present, so `# 1 "p2_sys_header_line_leave.c" 3` records `(name, line=1)` in `s1->sys_files`.
- On `# 5 "p2_sys_header_line_leave.c"` (no flag `3`), `file->sys` becomes `0`, but nothing closes the system-header line range in `s1->sys_files`.
- `diag_in_sys_header` (`source/driver/libtcc.c:1612-1621`) and `diag_sys_at` (`source/driver/libtcc.c:2225-2235`) still fall through to `tcc_sys_file(s1, fname, line)` (`source/driver/libtcc.c:2209-2219`) when `f->sys == 0`, which returns `line >= s1->sys_files[i].line` (`6 >= 1`), suppressing all subsequent warnings in `"p2_sys_header_line_leave.c"`.

Missing condition: `tcc_sys_mark_file` / `tcc_sys_file` (driven by `pp_line_marker` when `!(flags & 8)`) must track bounded `[start, end)` system-header line ranges per file instead of treating a system-header marker as extending to infinity.

## Regression lock

none

## Likely fix

Store `(name, start_line, end_line)` intervals in `s1->sys_files` (with `end_line == 0` meaning open-ended), close any open interval for `file->filename` at `line` in `pp_line_marker` when `!(flags & 8)`, and update `tcc_sys_file` / `diag_sys_at` to check `line >= start_line && (!end_line || line < end_line)`.

**Fix complexity:** M
