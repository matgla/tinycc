# `diag_state_at_ex` misses active `#pragma GCC diagnostic` after a `#line` directive moves `line_num` backwards

**Status:** open · **Severity:** wrong diagnostic (false warning / wrong `#pragma GCC diagnostic` state) · **Found:** 2026-12-16 (grouped review of `source/driver/libtcc.c`, judged "o0") · **Reported by:** Antigravity, 2026-12-16

## Summary

`diag_state_at_ex` (`source/driver/libtcc.c:1426-1460`) looks up the active `#pragma GCC diagnostic` snapshot for `(fname, line)` by scanning `s1->diag_snaps` for `d->file == name && d->line <= line` and picking the record with the largest `d->line`. When a `#line N` directive moves `file->line_num` backwards below the line where an earlier active `#pragma GCC diagnostic` was recorded (or `#line N "name"` renames `file->filename`), `d->line <= line` (or `d->file == name`) fails to match the active pragma snapshot, so `diag_state_at_ex` falls back to `diag_snaps[0]` (the command-line options) even at `-O0`.

## Reproducer

`out/t6c_line_num_diag.c` (`// diag: -Wparentheses`, judged `o0`):

```c
// diag: -Wparentheses
int f(int x);
int g(int x);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wparentheses"
#line 1
__attribute__((noinline)) int f(int x)
{
  if (x = 1)
    return 1;
  return 0;
}
#pragma GCC diagnostic pop

int main(void)
{
  return f(0);
}
```

| compiler / flags | output |
|---|---|
| `gcc -Wparentheses -c`, `clang -O2 -Wparentheses -c` | no warning |
| `tcc -O0, -O1, -O2, -Os -Wparentheses -c` | `t6c_line_num_diag.c:3: warning: suggest parentheses around assignment used as truth value` |

## Root cause

Pass: none (front end, `source/driver/libtcc.c:diag_state_at_ex`).
`diag_snaps` records `(file->filename, line)` at each `#pragma GCC diagnostic`, `unsafe`, and `#include` boundary, and `diag_state_at_ex` (lines 1436-1447) assumes logical `(file, line)` increases monotonically so `d->file == name && d->line <= line` finds the active pragma state. When `#line 1` resets `file->line_num` to `1` after the pragma at line `5`, `if (x = 1)` at logical line `3` satisfies `5 <= 3 == false`, so `diag_state_at_ex` skips `diag_snaps[1]` and returns `diag_snaps[0]` (`-Wparentheses` on).
Missing condition: `diag_state_at_ex` / `diag_snaps` must resolve diagnostic states using monotonic source/parse positions (or handle `#line` segments explicitly) rather than comparing logical `(file->filename, line_num)` across `#line` resets.

## Regression lock

none

## Likely fix

Record a monotonic physical/source position (or `#line` epoch/segment) alongside `(file, line)` in `diag_snaps` and at diagnostic sites (or when `!s1->in_replay` / immediate parse, keep logical-to-physical segments ordered so `diag_state_at_ex` matches within the active `#line` segment).

**Fix complexity:** M
