# `diag_in_sys_header` ignores explicit line before system-header marker when `f->sys` is set

**Status:** open · **Severity:** wrong diagnostic (missed warning on line before system-header marker at `-O0`) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary

When a deferred diagnostic (such as `-Warray-bounds=2` emitted at the closing `}` of a function) passes an explicit `line` that precedes a `# N "file" 3` system-header marker (or `#pragma GCC system_header`) appearing later in the same function, `diag_in_sys_header` returns 1 unconditionally because `f->sys` is 1 at `}`, suppressing the warning at `-O0` (while `-O1`/`-O2`/`-Os` emit it via saved-body replay).

## Reproducer

`out/p3_sys_header_before_pragma.c` (`// diag: -Warray-bounds=2`):

```c
// diag: -Warray-bounds=2
__attribute__((noinline)) static int user_f(void) {
  int a[2] = {1, 2};
  int i = 5;
  int x = a[i]; // expect-warning: array subscript 5 is above array bounds
# 6 "p3_sys_header_before_pragma.c" 3
  return x;
}
int main(void) { return user_f(); }
```

| compiler / flags | output |
|---|---|
| `gcc -O2 -Warray-bounds -c` | `5: warning: array subscript 5 is above array bounds of 'int[2]'` (rc 0) |
| `armv8m-tcc -O0 -Warray-bounds=2 -c` (judge `o0`) | no warning (rc 0) |
| `armv8m-tcc -O1, -O2, -Os -Warray-bounds=2 -c` | `5: warning: array subscript 5 is above array bounds of 'int[2]'` (rc 0) |

## Root cause

Pass: none (diagnostic system-header suppression).
- Line 6 (`# 6 "p3_sys_header_before_pragma.c" 3`) sets `file->sys = 1` and calls `tcc_sys_mark_file(s1, "p3_sys_header_before_pragma.c", 6)`.
- At the end of `user_f` (`}`, line 8, where `f->sys == 1`), `tcc_ir_ab_check` emits `-Warray-bounds=2` with explicit `line = 5` via `tcc_warning_once_at`.
- `diag_in_sys_header` (`source/driver/libtcc.c:1614-1615`) checks `if (fname == f->filename && f->sys) return 1;` before consulting `tcc_sys_file(s1, fname, line)` (line 1620), so it suppresses the warning on line 5 even though `s1->sys_files` marks the file as a system header only from line 6 onward.

Missing condition: when `line != 0` and `s1->nb_sys_files > 0`, `diag_in_sys_header` must check `tcc_sys_file(s1, fname, line)` for the diagnostic's actual `line` instead of returning 1 solely from `f->sys`.

## Regression lock

none

## Likely fix

In `diag_in_sys_header` (`source/driver/libtcc.c:1612-1621`), when `line != 0 && s1->nb_sys_files` is true (and `!s1->diag_replay_file`), consult `tcc_sys_file(s1, fname, line)` rather than short-circuiting on `fname == f->filename && f->sys` (checking that files marked from line 0 or with `#line` inside a whole-file system header keep `f->sys`).

**Fix complexity:** S
