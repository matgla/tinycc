# tcc -format: `tcc-format off` region inflates `st->out_line` via `&st->junk`, corrupting `st->vlines` for later blocks (not idempotent)

**Status:** open · **Severity:** correctness (tcc -format not idempotent) · **Found:** 2026-12-16 (review of ft_format) · **Reported by:** Antigravity, 2026-12-16

## Summary
In `ft_format`, tokens in a `tcc-format off` (`verbatim == 2`) region are first copied whole into `st->out` via `ft_copy_lines` (which advances `st->out_line` and records `st->vlines`), and then laid out into `st->junk` so frame state stays synchronized. However, `ft_newline` and `ft_write_tok` still increment `st->out_line` while `st->sink == &st->junk`, inflating `st->out_line` whenever the discarded layout has newlines. Any subsequent `#if 0` or `tcc-format off` region then records shifted `st->vlines` indices, causing `ft_wrap_long_lines` to treat normal code at those shifted line numbers as `verb = 1` (skipping bracket stack updates) and wrap lines with the wrong column.

## Reproducer
Program: `out/p4_off_vlines.c` (`// judge: format`)
```c
// judge: format
#include <stdio.h>
__attribute__((noinline)) int foo(int a) {
  return a;
}
int main(void) {
  // tcc-format off
  int a = 1; int b = 1; int c = 1; int d = 1;
  // tcc-format on
#if 0
  int s = 0;
#endif
  int r = 0;
  r = foo(
      a + b + c + d + 1000000000000000000LL && a + b + c + d + 2000000000000000000LL);
  printf("%d\n", r);
  return 0;
}
```
Judge: `hit {"format": "not idempotent", ...}` (once vs twice):
```
once:
  r = foo(
      a + b + c + d + 1000000000000000000LL &&
          a + b + c + d + 2000000000000000000LL);

twice:
  r = foo(
      a + b + c + d + 1000000000000000000LL &&
      a + b + c + d + 2000000000000000000LL);
```
Both built binaries print `1`.

## Root cause
Pass: none (tcc -format). `source/driver/tcc_format.c`: `ft_format` (lines 2876-2890) sets `st->sink = &st->junk`, and `ft_newline` (lines 886, 890) and `ft_write_tok` (lines 919, 959) increment `st->out_line++` without checking `st->sink == &st->out`. The four statements on one line in the `tcc-format off` block cause `ft_sig` into `junk` to add 3 extra increments to `st->out_line`, shifting the `#if 0` body's `st->vlines` range `[13, 13]` onto line 13 (`  r = foo(`). In `ft_wrap_long_lines` (lines 2469-2477), `verb` is true on `r = foo(`, so `fw_scan` runs on a scratch stack and never pushes `(` onto `k`. Line 14 then wraps after `&&` using `brk_col` (column 10) instead of `foo(`'s indent (column 6), and the second `tcc -format` run moves it back to column 6.
Missing condition: `st->out_line` must only be incremented when writing to `&st->out`, not when discarding output into `&st->junk`.

## Regression lock
none

## Likely fix
Guard all `st->out_line++` updates in `ft_newline` and `ft_write_tok` with `if (st->sink == &st->out)`. (Also verify `ft_wrap_long_lines` `verb` handling on `tcc-format off` blocks that open `(`/`[` across the `off` boundary.)

**Fix complexity:** S
